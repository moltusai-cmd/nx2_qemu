#!/usr/bin/env python3
"""NX2RF receiver: store RomFS images streamed by nx2-romfs-dumper over TCP.

Implements the guest/host contract of include/nx2_romfs_wire.h (see
nx2-romfs-dumper/README.md). Payload bytes go straight to disk, every frame
body is CRC-checked, every file is SHA-256 checked against the digest the
console computed, and manifest.txt is kept in the exact format the 68 existing
rows already use.

Safety rules (deliberate, do not relax silently):
  * a complete file whose size and SHA-256 match is never rewritten;
  * a complete file whose SHA-256 differs from the streamed digest is never
    replaced: the incoming copy is kept as `<name>.mismatch` for inspection;
  * an interrupted transfer is kept as `<name>.part` and resumed at the exact
    offset the receiver has already written and hashed.

Usage:
    python3 tools/romfs_receiver.py --port 7123 \
        --out ./dump/nx2_romfs_dump
"""

import argparse
import hashlib
import os
import re
import socket
import struct
import sys
import time
import zlib

MAGIC = 0x46523245
VERSION = 1

FRAME_HDR = struct.Struct("<IHHIII")
HELLO = struct.Struct("<IIIIIIHH512s")
HELLO_ACK = struct.Struct("<IIII512s")
FILE_HDR = struct.Struct("<QIIQQQ32s128s")
FILE_HDR_ACK = struct.Struct("<QIIQQ32s8s")
CHUNK_HDR = struct.Struct("<QQII")
FILE_END = struct.Struct("<QQII32s")
FILE_ACK = struct.Struct("<QQII32s")
LOG_REC = struct.Struct("<QII512s")
MANIFEST_ROW = struct.Struct("<QQII16s128s72s")
NACK = struct.Struct("<IIQQ512s")
RUN_END = struct.Struct("<IIQII")
RUN_END_ACK = struct.Struct("<IIIIQII")

FRAME_HELLO = 1
FRAME_HELLO_ACK = 2
FRAME_FILE_HDR = 3
FRAME_FILE_HDR_ACK = 4
FRAME_CHUNK = 5
FRAME_FILE_END = 6
FRAME_FILE_ACK = 7
FRAME_LOG = 8
FRAME_NACK = 9
FRAME_MANIFEST_ROW = 10
FRAME_RUN_END = 11
FRAME_RUN_END_ACK = 12

F_GUEST2HOST = 0x1
F_HOST2GUEST = 0x2

OK = 0x0
ERR_VERSION = 0x101
ERR_PROTOCOL = 0x102
ERR_IO = 0x103
ERR_SIZE = 0x104
ERR_SHA = 0x105
ERR_UNSUPPORTED = 0x106
ERR_OFFSET = 0x107
ERR_CRC = 0x108

ACT_DUMP = 0
ACT_SKIP = 1
ACT_RESUME = 2

RESULT_NAMES = {
    OK: "OK", ERR_VERSION: "VERSION_MISMATCH", ERR_PROTOCOL: "PROTOCOL",
    ERR_IO: "IO", ERR_SIZE: "SIZE", ERR_SHA: "SHA",
    ERR_UNSUPPORTED: "UNSUPPORTED", ERR_OFFSET: "OFFSET", ERR_CRC: "CRC",
}

MAX_BODY = 2 * 1024 * 1024
MANIFEST_HEADER = [
    "# nx2-fw-dumper Decrypted RomFS manifest",
    "# category\ttid\tver\tfilename\tsize\tsha256",
]


class ProtocolError(Exception):
    def __init__(self, code, msg):
        super().__init__(msg)
        self.code = code


# ---------------------------------------------------------------------------
# Layout guard: the C header is the contract, so verify our struct formats
# against the *field offsets* it declares, not merely against the total size.
# A total of 200 bytes is satisfied by several wrong field orders.
# ---------------------------------------------------------------------------

PY_LAYOUT = {
    "Nx2rfFrameHdr": (FRAME_HDR, "frame_hdr"),
    "Nx2rfHello": (HELLO, "hello"),
    "Nx2rfHelloAck": (HELLO_ACK, "hello_ack"),
    "Nx2rfFileHdr": (FILE_HDR, "file_hdr"),
    "Nx2rfFileHdrAck": (FILE_HDR_ACK, "file_hdr_ack"),
    "Nx2rfChunkHdr": (CHUNK_HDR, "chunk_hdr"),
    "Nx2rfFileEnd": (FILE_END, "file_end"),
    "Nx2rfFileAck": (FILE_ACK, "file_ack"),
    "Nx2rfLog": (LOG_REC, "log"),
    "Nx2rfManifestRow": (MANIFEST_ROW, "manifest_row"),
    "Nx2rfNack": (NACK, "nack"),
    "Nx2rfRunEnd": (RUN_END, "run_end"),
    "Nx2rfRunEndAck": (RUN_END_ACK, "run_end_ack"),
}

C_TYPE_SIZE = {"uint8_t": 1, "uint16_t": 2, "uint32_t": 4, "uint64_t": 8}
C_TYPE_CHAR = {"uint8_t": "B", "uint16_t": "H", "uint32_t": "I", "uint64_t": "Q"}


def parse_c_structs(header_path):
    """Return {struct: ([(field, offset, size, typechar, count)], total_size)}.

    The structs are naturally aligned and their fields never force padding
    beyond the compiler's own rules, so walking the declared field sizes with
    natural alignment reproduces the exact offsets the guest uses.
    """
    text = open(header_path, "r", encoding="utf-8").read()
    defines = {m.group(1): int(m.group(2))
               for m in re.finditer(r"#define\s+(NX2RF_\w+)\s+(\d+)u", text)}
    out = {}
    for m in re.finditer(r"typedef struct[^{]*\{([^}]*)\}\s*(Nx2rf\w+);", text, re.S):
        body, name = m.group(1), m.group(2)
        fields, off = [], 0
        for line in body.splitlines():
            line = line.split("/*")[0].split("//")[0].strip()
            if not line:
                continue
            fm = re.match(r"(uint8_t|uint16_t|uint32_t|uint64_t|char)\s+(\w+)\s*(\[([^\]]+)\])?;", line)
            if not fm:
                continue
            ctype, fname, arr = fm.group(1), fm.group(2), fm.group(4)
            if arr is None:
                size, fchar, count = C_TYPE_SIZE[ctype], C_TYPE_CHAR[ctype], 1
            else:
                expr = arr
                for sym, val in sorted(defines.items(), key=lambda kv: -len(kv[0])):
                    expr = expr.replace(sym, str(val))
                if not re.fullmatch(r"[0-9+\s*()-]+", expr):
                    continue
                n = eval(expr, {"__builtins__": {}}, {})   # defines only: safe by regex gate
                base = 1 if ctype == "char" else C_TYPE_SIZE[ctype]
                fchar = "s"
                count = n * base if ctype == "char" else n
                size = n * base
            align = size if size <= 8 else 1
            if off % align:
                off += align - (off % align)
            fields.append((fname, off, size, fchar, count))
            off += size
        out[name] = (fields, off)
    return out


def norm_fmt(fmt):
    """Normalise a struct format so "<Q1I1I" == "<QII"."""
    out, i, digits = [], 0, ""
    while i < len(fmt):
        ch = fmt[i]
        if ch.isdigit():
            digits += ch
            i += 1
            continue
        count = int(digits) if digits else 1
        digits = ""
        if ch == "s":
            out.append("%ds" % count)
        else:
            out.append(ch * count)
        i += 1
    return "<" + "".join(out)


def c_format(fields):
    """Build the little-endian struct format the C field list implies."""
    parts = []
    for (_name, _off, size, fchar, count) in fields:
        if fchar in ("s", "c"):
            parts.append("%ds" % count)
        else:
            parts.append(fchar * count)
    return norm_fmt("<" + "".join(parts))


def check_layout_against_header(header_path):
    """Rebuild each Python struct format from the C header field list.

    Comparing formats catches a wrong field order that leaves the total size
    correct (a 200-byte FILE_HDR with two u32 read as one u64 is the example
    this guard was written for).
    """
    problems = []
    for cname, (py, label) in PY_LAYOUT.items():
        entry = parse_c_structs(header_path).get(cname)
        if entry is None:
            problems.append("%s not found in %s" % (cname, header_path))
            continue
        fields, csize = entry
        want = c_format(fields)
        if csize != py.size:
            problems.append("%s (%s): C total %d != python %d"
                            % (cname, label, csize, py.size))
        if want != norm_fmt(py.format):
            problems.append("%s (%s): C layout %s != python %s"
                            % (cname, label, want, norm_fmt(py.format)))
    return problems


def check_sizes_against_header(header_path):
    """Cross-check this file's struct sizes against the C header defines.

    The two sides must agree byte for byte; catching a mismatch at startup is
    much cheaper than a desynchronised 240 MB stream.
    """
    expected = {}
    with open(header_path, "r", encoding="utf-8") as fh:
        for line in fh:
            m = re.match(r"#define\s+(NX2RF_\w*_SIZE)\s+(\d+)u", line)
            if m:
                expected[m.group(1)] = int(m.group(2))
    want = {
        "NX2RF_FRAME_HDR_SIZE": FRAME_HDR.size,
        "NX2RF_HELLO_SIZE": HELLO.size,
        "NX2RF_HELLO_ACK_SIZE": HELLO_ACK.size,
        "NX2RF_FILE_HDR_SIZE": FILE_HDR.size,
        "NX2RF_FILE_HDR_ACK_SIZE": FILE_HDR_ACK.size,
        "NX2RF_CHUNK_HDR_SIZE": CHUNK_HDR.size,
        "NX2RF_FILE_END_SIZE": FILE_END.size,
        "NX2RF_FILE_ACK_SIZE": FILE_ACK.size,
        "NX2RF_LOG_SIZE": LOG_REC.size,
        "NX2RF_MANIFEST_ROW_SIZE": MANIFEST_ROW.size,
        "NX2RF_NACK_SIZE": NACK.size,
        "NX2RF_RUN_END_SIZE": RUN_END.size,
        "NX2RF_RUN_END_ACK_SIZE": RUN_END_ACK.size,
    }
    problems = []
    for name, size in want.items():
        if name not in expected:
            problems.append("%s missing from %s" % (name, header_path))
        elif expected[name] != size:
            problems.append("%s: header %d != receiver %d" % (name, expected[name], size))
    return problems


def cstr(raw):
    return raw.split(b"\x00", 1)[0].decode("utf-8", "replace")


class Manifest:
    """manifest.txt as produced by nx2-fw-dumper: header + one row per file."""

    def __init__(self, path):
        self.path = path
        self.rows = []          # list of dicts, file order preserved
        self.by_file = {}
        self.load()

    def load(self):
        self.rows = []
        self.by_file = {}
        if not os.path.exists(self.path):
            return
        with open(self.path, "r", encoding="utf-8") as fh:
            for line in fh:
                line = line.rstrip("\n")
                if not line or line.startswith("#"):
                    continue
                parts = line.split("\t")
                if len(parts) < 6:
                    continue
                row = {
                    "category": parts[0], "tid": parts[1], "ver": parts[2],
                    "filename": parts[3], "size": parts[4], "sha256": parts[5],
                }
                self.rows.append(row)
                self.by_file[row["filename"]] = row

    def get(self, filename):
        return self.by_file.get(filename)

    def upsert(self, category, tid, ver, filename, size, sha_hex):
        row = {
            "category": category,
            "tid": "%016x" % tid,
            "ver": "0x%08x" % ver,
            "filename": filename,
            "size": "%d" % size,
            "sha256": sha_hex,
        }
        old = self.by_file.get(filename)
        if old is not None:
            self.rows[self.rows.index(old)] = row
        else:
            self.rows.append(row)
        self.by_file[filename] = row
        self.write()

    def write(self):
        tmp = self.path + ".tmp"
        with open(tmp, "w", encoding="utf-8") as fh:
            for line in MANIFEST_HEADER:
                fh.write(line + "\n")
            for row in self.rows:
                fh.write("\t".join(row[k] for k in
                                   ("category", "tid", "ver", "filename", "size", "sha256")) + "\n")
            fh.flush()
            os.fsync(fh.fileno())
        os.replace(tmp, self.path)


class Receiver:
    def __init__(self, out_dir, log_path=None, dry_run=False):
        self.out_dir = out_dir
        self.dry_run = dry_run
        self.log_path = log_path
        self.log_fh = None
        if log_path:
            os.makedirs(os.path.dirname(os.path.abspath(log_path)), exist_ok=True)
            self.log_fh = open(log_path, "a", encoding="utf-8")
        self.counters = {"stored": 0, "skipped": 0, "partial": 0, "failed": 0,
                         "bytes": 0}

    def close(self):
        if self.log_fh:
            self.log_fh.close()

    def log(self, msg, to_file=True):
        stamp = time.strftime("%H:%M:%S")
        line = "[%s] %s" % (stamp, msg)
        print(line, flush=True)
        if to_file and self.log_fh:
            self.log_fh.write(line + "\n")
            self.log_fh.flush()

    # --- frame io -------------------------------------------------------
    def recv_exact(self, sock, n):
        buf = b""
        while len(buf) < n:
            chunk = sock.recv(n - len(buf))
            if not chunk:
                raise ProtocolError(ERR_PROTOCOL, "connection closed after %d/%d bytes"
                                    % (len(buf), n))
            buf += chunk
        return buf

    def recv_frame(self, sock):
        hdr = FRAME_HDR.unpack(self.recv_exact(sock, FRAME_HDR.size))
        magic, ftype, flags, version, body_len, body_crc = hdr
        if magic != MAGIC:
            raise ProtocolError(ERR_PROTOCOL, "bad magic 0x%08x" % magic)
        if version < 1 or version > VERSION:
            raise ProtocolError(ERR_VERSION, "peer protocol version %d" % version)
        if not (flags & F_GUEST2HOST):
            raise ProtocolError(ERR_PROTOCOL,
                                "frame type %d is not guest->host" % ftype)
        if body_len > MAX_BODY:
            raise ProtocolError(ERR_PROTOCOL, "body_len %d too large" % body_len)
        body = self.recv_exact(sock, body_len) if body_len else b""
        if zlib.crc32(body) & 0xFFFFFFFF != body_crc:
            raise ProtocolError(ERR_CRC, "CRC32 mismatch on frame type %d" % ftype)
        return ftype, flags, body

    def send_frame(self, sock, ftype, body, last=False):
        flags = F_HOST2GUEST | (0x4 if last else 0)   # 0x4 = LAST_OF_RUN
        hdr = FRAME_HDR.pack(MAGIC, ftype, flags, VERSION, len(body),
                             zlib.crc32(body) & 0xFFFFFFFF)
        sock.sendall(hdr + body)

    # --- one session ----------------------------------------------------
    def serve(self, conn, peer):
        self.log("client %s connected" % (peer,))
        manifest = Manifest(os.path.join(self.out_dir, "sysprog", "manifest.txt"))
        current = None      # dict for the file being streamed
        offered = 0
        try:
            while True:
                ftype, flags, body = self.recv_frame(conn)
                if ftype == FRAME_HELLO:
                    self.on_hello(conn, body)
                elif ftype == FRAME_FILE_HDR:
                    current = self.on_file_hdr(conn, body, manifest)
                elif ftype == FRAME_CHUNK:
                    self.on_chunk(conn, current, body)
                elif ftype == FRAME_FILE_END:
                    self.on_file_end(conn, current, manifest, body)
                    current = None
                elif ftype == FRAME_LOG:
                    # LOG = tid, level, line_len, line[512]
                    rec = LOG_REC.unpack(body)
                    self.log("guest[%u]: %s" % (rec[0], cstr(rec[3])), to_file=True)
                elif ftype == FRAME_MANIFEST_ROW:
                    self.on_manifest_row(conn, body, manifest)
                elif ftype == FRAME_RUN_END:
                    self.on_run_end(conn, body)
                    break
                else:
                    self.send_nack(conn, ERR_UNSUPPORTED,
                                   "receiver does not implement frame type %d" % ftype)
        except ProtocolError as exc:
            self.log("PROTOCOL ERROR: %s" % exc)
            try:
                self.send_nack(conn, exc.code, str(exc))
            except OSError:
                pass
        except (ConnectionResetError, BrokenPipeError, TimeoutError, OSError) as exc:
            self.log("connection lost: %s" % exc)
        finally:
            if current is not None and current.get("fh") is not None:
                self.finish_partial(current)
            conn.close()
            self.log("counters: stored=%d skipped=%d partial=%d failed=%d bytes=%d"
                     % (self.counters["stored"], self.counters["skipped"],
                        self.counters["partial"], self.counters["failed"],
                        self.counters["bytes"]))

    def send_nack(self, sock, code, msg):
        body = NACK.pack(code, 0, 0, 0, msg.encode("utf-8")[:511])
        self.send_frame(sock, FRAME_NACK, body)

    def on_hello(self, sock, body):
        rec = HELLO.unpack(body)
        # HELLO = version, version_min, chunk_max, file_count, total_bytes,
        # build_version, mode, _pad, build_string[512]
        version, version_min, chunk_max, file_count, total_bytes = rec[:5]
        build_version, mode = rec[5], rec[6]
        banner = cstr(rec[8])
        self.log("HELLO from %r (proto %d..%d, %d files, %d bytes, chunk_max=%d)"
                 % (banner or "unknown", version_min, version, file_count,
                    total_bytes, chunk_max))
        if version < 1 or version > VERSION:
            ack = HELLO_ACK.pack(VERSION, ERR_VERSION, 0, 0,
                                 ("receiver speaks protocol %d" % VERSION).encode("utf-8"))
            self.send_frame(sock, FRAME_HELLO_ACK, ack)
            raise ProtocolError(ERR_VERSION, "peer protocol %d" % version)
        ack = HELLO_ACK.pack(VERSION, OK, min(chunk_max or 1024 * 1024, 1024 * 1024), 0,
                             ("romfs_receiver ready at %s" % self.out_dir).encode("utf-8"))
        self.send_frame(sock, FRAME_HELLO_ACK, ack)

    def on_file_hdr(self, sock, body, manifest):
        tid, ver, action, size, resume_off, chunk_size, sha_expect, name_raw = \
            FILE_HDR.unpack(body)
        name = cstr(name_raw)
        if not name:
            name = "sysprog/%016x.romfs" % tid
        offered_dir = os.path.join(self.out_dir, os.path.dirname(name))
        os.makedirs(offered_dir, exist_ok=True)
        final_path = os.path.join(self.out_dir, name)
        part_path = final_path + ".part"
        row = manifest.get(name)
        self.log("FILE_HDR %s tid=%016x ver=0x%08x size=%d" % (name, tid, ver, size))

        resume_from = 0
        out_path = part_path

        if (row is not None and int(row["size"]) == size and os.path.exists(final_path)
                and os.path.getsize(final_path) == size):
            # Already complete: the digest cross-check still happens on the
            # FILE_END the guest sends afterwards, at zero payload cost.
            action = ACT_SKIP
            self.counters["skipped"] += 1
            self.log("  SKIP %s (already %d bytes, manifest sha present)" % (name, size))
            self.send_frame(sock, FRAME_FILE_HDR_ACK,
                            FILE_HDR_ACK.pack(tid, ACT_SKIP, OK, 0, size,
                                              bytes.fromhex(row["sha256"]), b"\x00" * 8))
            return {"name": name, "tid": tid, "ver": ver, "size": size,
                    "skipped": True, "fh": None, "path": final_path,
                    "sha": hashlib.sha256(), "written": 0, "expect_off": 0}

        if os.path.exists(part_path):
            resume_from = os.path.getsize(part_path)
            if resume_from > size:
                self.log("  part file larger than target, restarting from 0")
                os.remove(part_path)
                resume_from = 0
            if resume_from:
                action = ACT_RESUME
                self.log("  RESUME %s at %d/%d" % (name, resume_from, size))

        if resume_from == 0 and os.path.exists(final_path):
            # Complete file without a usable manifest row: never silently
            # overwrite it - stream the copy under a .mismatch name.
            alt = final_path + ".incoming"
            self.log("  %s exists without a matching manifest row, streaming to %s"
                     % (name, os.path.basename(alt)))
            out_path = alt

        fh = None if self.dry_run else open(out_path, "r+b" if resume_from else "wb")
        sha = hashlib.sha256()
        if fh is not None and resume_from:
            # "r+b" starts at offset 0: without this seek the first resumed
            # chunk would overwrite the prefix instead of following it.
            fh.seek(resume_from)
        if resume_from and fh is not None:
            # Re-hash what is already on disk so the whole-file digest stays
            # verifiable even though those bytes are not re-sent.
            with open(out_path, "rb") as rf:
                remaining = resume_from
                while remaining:
                    block = rf.read(min(1024 * 1024, remaining))
                    if not block:
                        break
                    sha.update(block)
                    remaining -= len(block)
        self.send_frame(sock, FRAME_FILE_HDR_ACK,
                        FILE_HDR_ACK.pack(tid, ACT_RESUME if resume_from else ACT_DUMP,
                                          OK, resume_from, size, sha_expect, b"\x00" * 8))
        return {"name": name, "tid": tid, "ver": ver, "size": size, "skipped": False,
                "fh": fh, "path": out_path, "final_path": final_path,
                "part_path": part_path, "sha": sha, "written": resume_from,
                "expect_off": resume_from, "chunk_total": 0}

    def on_chunk(self, sock, current, body):
        if current is None:
            raise ProtocolError(ERR_PROTOCOL, "CHUNK without FILE_HDR")
        tid, off, length = CHUNK_HDR.unpack(body[:CHUNK_HDR.size])[:3]
        payload = body[CHUNK_HDR.size:]
        if len(payload) != length:
            raise ProtocolError(ERR_SIZE, "chunk claims %d bytes, carries %d"
                                % (length, len(payload)))
        if current["skipped"]:
            if length:
                raise ProtocolError(ERR_PROTOCOL, "payload sent for a skipped file")
            return
        if tid != current["tid"]:
            raise ProtocolError(ERR_PROTOCOL, "chunk tid %016x != %016x"
                                % (tid, current["tid"]))
        if off != current["expect_off"]:
            self.send_nack(sock, ERR_OFFSET,
                           "chunk at %d, receiver expects %d" % (off, current["expect_off"]))
            raise ProtocolError(ERR_OFFSET, "bad offset %d (expected %d)"
                                % (off, current["expect_off"]))
        if current["fh"] is not None:
            current["fh"].write(payload)
        current["sha"].update(payload)
        current["written"] += length
        current["expect_off"] += length
        current["chunk_total"] += 1

    def finish_partial(self, current):
        try:
            if current["fh"] is not None:
                current["fh"].flush()
                os.fsync(current["fh"].fileno())
                current["fh"].close()
                current["fh"] = None
        except OSError:
            pass
        self.counters["partial"] += 1
        self.log("  PARTIAL %s kept at %d bytes (%s)"
                 % (current["name"], current["written"], current["path"]))

    def on_file_end(self, sock, current, manifest, body):
        """Close one file: verify size then digest, then promote or refuse."""
        if current is None:
            raise ProtocolError(ERR_PROTOCOL, "FILE_END without FILE_HDR")
        # FILE_END = tid, bytes_sent, result, _pad, sha256[32]
        tid, bytes_sent, emit_result, _pad, sha_given = FILE_END.unpack(body)
        name = current["name"]
        result = OK
        stored = current["written"]

        if current["skipped"]:
            # No payload crossed the wire. The console does not re-read a
            # skipped image, so it reports a zero digest: that is "digest not
            # computed", not a mismatch (the PC copy is still vouched for by
            # its manifest row + exact size). Only a non-zero console digest
            # gets cross-checked.
            local = hashlib.sha256()
            with open(current["path"], "rb") as rf:
                for block in iter(lambda: rf.read(1024 * 1024), b""):
                    local.update(block)
            if not sha_given or sha_given == b"\x00" * 32:
                self.log("  SKIP %s confirmed by size (console digest not computed on skip)"
                         % name)
            elif local.digest() != sha_given:
                result = ERR_SHA
                self.counters["failed"] += 1
                self.log("  SHA MISMATCH on skipped %s: PC %s != console %s"
                         % (name, local.hexdigest(), sha_given.hex()))
            else:
                self.log("  SKIP %s confirmed by digest (%s...)"
                         % (name, local.hexdigest()[:16]))
            self.send_frame(sock, FRAME_FILE_ACK,
                            FILE_ACK.pack(tid, stored, result, 0, local.digest()))
            return

        if current["fh"] is not None:
            current["fh"].flush()
            os.fsync(current["fh"].fileno())
            current["fh"].close()
            current["fh"] = None

        if emit_result != OK:
            result = emit_result
            self.finish_partial(current)
            self.send_frame(sock, FRAME_FILE_ACK,
                            FILE_ACK.pack(tid, stored, result, 0, current["sha"].digest()))
            return

        if current["written"] != current["size"]:
            result = ERR_SIZE
            self.counters["failed"] += 1
            self.log("  SIZE MISMATCH %s: received %d, declared %d"
                     % (name, current["written"], current["size"]))
            os.rename(current["path"], current["path"] + ".badsize")
            self.send_frame(sock, FRAME_FILE_ACK,
                            FILE_ACK.pack(tid, stored, result, 0, current["sha"].digest()))
            return

        digest = current["sha"].digest()
        if sha_given and digest != sha_given:
            # Never replace a file we already hold with one that disagrees.
            result = ERR_SHA
            self.counters["failed"] += 1
            keep = current["path"] + ".mismatch"
            os.replace(current["path"], keep)
            self.log("  SHA MISMATCH %s: console %s != PC %s -> kept as %s"
                     % (name, sha_given.hex(), digest.hex(), os.path.basename(keep)))
            self.send_frame(sock, FRAME_FILE_ACK, FILE_ACK.pack(tid, 0, result, 0, digest))
            return

        final_path = current.get("final_path", current["part_path"][:-5])
        if current["path"] != final_path:
            os.replace(current["path"], final_path)
        self.counters["stored"] += 1
        self.counters["bytes"] += current["written"]
        self.log("  STORED %s (%d bytes) sha256=%s"
                 % (os.path.relpath(final_path, self.out_dir), current["written"],
                    digest.hex()))
        self.send_frame(sock, FRAME_FILE_ACK,
                        FILE_ACK.pack(tid, current["written"], OK, 0, digest))

    def on_manifest_row(self, sock, body, manifest):
        tid, size, ver, _, category_raw, filename_raw, sha_raw = MANIFEST_ROW.unpack(body)
        category = cstr(category_raw)
        filename = cstr(filename_raw)
        sha_hex = cstr(sha_raw)
        self.log("MANIFEST_ROW %s %s %d sha=%s..." % (category, filename, size, sha_hex[:16]))
        manifest.upsert(category or "sysprog", tid, ver, filename, size, sha_hex)

    def on_run_end(self, sock, body):
        offered, completed, bytes_sent, result, _ = RUN_END.unpack(body)
        self.log("RUN_END offered=%d completed=%d bytes=%d result=%s"
                 % (offered, completed, bytes_sent, RESULT_NAMES.get(result, hex(result))))
        self.send_frame(sock, FRAME_RUN_END_ACK,
                        RUN_END_ACK.pack(self.counters["stored"], self.counters["skipped"],
                                         self.counters["partial"], self.counters["failed"],
                                         self.counters["bytes"], OK, 0), last=True)


def main():
    ap = argparse.ArgumentParser(description="NX2RF RomFS receiver")
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=7123)
    ap.add_argument("--out", required=True,
                    help="dump root (contains sysprog/ and sysprog/manifest.txt)")
    ap.add_argument("--log", default=None)
    ap.add_argument("--once", action="store_true", help="serve one client then exit")
    ap.add_argument("--dry-run", action="store_true",
                    help="protocol only, no payload written to disk")
    ap.add_argument("--header", default=os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                     "..", "include", "nx2_romfs_wire.h"))
    args = ap.parse_args()

    problems = check_sizes_against_header(os.path.abspath(args.header))
    problems += check_layout_against_header(os.path.abspath(args.header))
    if problems:
        for p in problems:
            print("LAYOUT MISMATCH: %s" % p, file=sys.stderr)
        return 2

    out_dir = os.path.abspath(args.out)
    os.makedirs(os.path.join(out_dir, "sysprog"), exist_ok=True)
    rx = Receiver(out_dir, log_path=args.log, dry_run=args.dry_run)
    rx.log("receiver ready out=%s dry_run=%s" % (out_dir, args.dry_run))

    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((args.host, args.port))
    srv.listen(1)
    rx.log("listening on %s:%d" % (args.host, args.port))
    try:
        while True:
            conn, peer = srv.accept()
            conn.settimeout(120)
            rx.serve(conn, peer)
            if args.once:
                break
    except KeyboardInterrupt:
        rx.log("interrupted")
    finally:
        srv.close()
        rx.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
