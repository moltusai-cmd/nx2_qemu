#!/usr/bin/env python3
"""NX2RF loopback self-test: simulated console emitter vs. the PC receiver.

Runs the real Receiver class from tools/romfs_receiver.py in a worker thread
and drives it with an emitter built from include/nx2_romfs_wire.h layouts. The
fixtures are RomFS images already dumped from the console, so "stored == the
bytes the console really has" is checked against a known SHA-256.

Covered: handshake, version mismatch, full transfer, skip of an identical
file, resume after a cut at an arbitrary offset, size mismatch, SHA mismatch
(must not overwrite the good copy), bad chunk offset, manifest format against
the manifest the console dumper already produced.

Usage:
    python3 tools/test_romfs_loopback.py [--keep] [--big]
"""

import argparse
import hashlib
import os
import shutil
import socket
import struct
import sys
import tempfile
import threading
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import romfs_receiver as rx          # noqa: E402  (the implementation under test)

FIXTURES = [
    ("040000000000100c.romfs", "sysprog/040000000000100c.romfs",
     "./dump/nx2_romfs_dump/sysprog/040000000000100c.romfs"),
    ("0400000000001000.romfs", "sysprog/0400000000001000.romfs",
     "./dump/nx2_romfs_dump/sysprog/0400000000001000.romfs"),
]
REAL_MANIFEST = "./dump/nx2_romfs_dump/manifest.txt"

results = []


def check(name, ok, detail=""):
    results.append((name, bool(ok), detail))
    print("%-46s %s   %s" % (name, "PASS" if ok else "FAIL", detail), flush=True)


# --- emitter side, straight from the C header layouts ------------------------

def frame(htype, body, last=False):
    flags = rx.F_GUEST2HOST | (0x4 if last else 0)
    hdr = rx.FRAME_HDR.pack(rx.MAGIC, htype, flags, rx.VERSION,
                            len(body), zlib.crc32(body) & 0xFFFFFFFF)
    return hdr + body


def recv_frame(sock, want_host=True):
    """Frame reader for the host->guest direction (the receiver's own reader
    insists on the guest->host flag, so the emitter needs its own)."""
    def recv_exact(n):
        buf = b""
        while len(buf) < n:
            chunk = sock.recv(n - len(buf))
            if not chunk:
                raise AssertionError("connection closed after %d/%d bytes" % (len(buf), n))
            buf += chunk
        return buf

    magic, ftype, flags, version, body_len, body_crc = \
        rx.FRAME_HDR.unpack(recv_exact(rx.FRAME_HDR.size))
    if magic != rx.MAGIC:
        raise AssertionError("bad magic 0x%08x" % magic)
    if version != rx.VERSION:
        raise AssertionError("peer version %d" % version)
    host_dir = bool(flags & rx.F_HOST2GUEST)
    if host_dir != want_host:
        raise AssertionError("frame type %d has wrong direction flag 0x%x" % (ftype, flags))
    body = recv_exact(body_len) if body_len else b""
    if zlib.crc32(body) & 0xFFFFFFFF != body_crc:
        raise AssertionError("CRC mismatch on frame type %d" % ftype)
    return ftype, flags, body


class Emitter:
    """Speaks the guest half of the protocol, like source/tcpout.c does."""

    def __init__(self, port, chunk_max=1024 * 1024):
        self.sock = socket.create_connection(("127.0.0.1", port), timeout=60)
        self.chunk_max = chunk_max

    def hello(self, version=rx.VERSION, banner="simulated dumper"):
        body = rx.HELLO.pack(version, 1, self.chunk_max, 0, 0, 0x010500, 0, 0,
                             banner.encode("utf-8"))
        self.sock.sendall(frame(rx.FRAME_HELLO, body))
        ftype, _, rbody = recv_frame(self.sock)
        if ftype != rx.FRAME_HELLO_ACK:
            raise AssertionError("no HELLO_ACK (got type %d)" % ftype)
        rec = rx.HELLO_ACK.unpack(rbody)
        return rec[0], rec[1], rx.cstr(rec[4])

    def begin_file(self, tid, ver, name, size, sha=b""):
        body = rx.FILE_HDR.pack(tid, ver, rx.ACT_DUMP, size, 0, self.chunk_max,
                                sha, name.encode("utf-8"))
        self.sock.sendall(frame(rx.FRAME_FILE_HDR, body))
        ftype, _, rbody = recv_frame(self.sock)
        assert ftype == rx.FRAME_FILE_HDR_ACK, "expected FILE_HDR_ACK, got %d" % ftype
        rec = rx.FILE_HDR_ACK.unpack(rbody)
        return rec[1], rec[2], rec[3]        # action, result, resume_off

    def chunk(self, tid, off, payload):
        body = rx.CHUNK_HDR.pack(tid, off, len(payload), 0) + payload
        self.sock.sendall(frame(rx.FRAME_CHUNK, body))

    def end_file(self, tid, sent, result, sha):
        body = rx.FILE_END.pack(tid, sent, result, 0, sha)
        self.sock.sendall(frame(rx.FRAME_FILE_END, body))
        ftype, _, rbody = recv_frame(self.sock)
        assert ftype == rx.FRAME_FILE_ACK, "expected FILE_ACK, got %d" % ftype
        rec = rx.FILE_ACK.unpack(rbody)
        return rec[1], rec[2], rec[4]        # stored, result, receiver sha

    def manifest_row(self, tid, ver, name, size, sha_hex):
        body = rx.MANIFEST_ROW.pack(tid, size, ver, 0, b"sysprog",
                                    name.encode("utf-8"), sha_hex.encode("utf-8"))
        self.sock.sendall(frame(rx.FRAME_MANIFEST_ROW, body))

    def log(self, msg):
        body = rx.LOG_REC.pack(0, 0, 0, msg.encode("utf-8")[:511])
        self.sock.sendall(frame(rx.FRAME_LOG, body))

    def run_end(self, offered, completed, nbytes):
        self.sock.sendall(frame(rx.FRAME_RUN_END,
                                rx.RUN_END.pack(offered, completed, nbytes, rx.OK, 0),
                                last=True))
        ftype, _, rbody = recv_frame(self.sock)
        assert ftype == rx.FRAME_RUN_END_ACK, "expected RUN_END_ACK, got %d" % ftype
        return rx.RUN_END_ACK.unpack(rbody)

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass


# --- test driver ------------------------------------------------------------

class Server:
    def __init__(self, out_dir, log_path):
        self.rx = rx.Receiver(out_dir, log_path=log_path)
        self.srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.srv.bind(("127.0.0.1", 0))
        self.srv.listen(4)
        self.port = self.srv.getsockname()[1]
        self.stop = False
        self.sessions = 0
        self.th = threading.Thread(target=self._loop, daemon=True)

    def _loop(self):
        while not self.stop:
            try:
                conn, peer = self.srv.accept()
            except OSError:
                return
            conn.settimeout(120)
            self.sessions += 1
            self.rx.serve(conn, peer)

    def start(self):
        self.th.start()

    def shutdown(self):
        self.stop = True
        self.srv.close()
        self.th.join(timeout=5)
        self.rx.close()


def stream_file(em, tid, ver, name, data, chunk_max, sha=None, cut_at=None):
    """Stream one image; return (action, resume_off, bytes_sent, ack_result)."""
    want_sha = sha if sha is not None else hashlib.sha256(data).digest()
    action, result, resume_off = em.begin_file(tid, ver, name, len(data), want_sha)
    if action == rx.ACT_SKIP:
        _, res, _ = em.end_file(tid, 0, rx.OK, want_sha)
        return action, resume_off, 0, res
    off = resume_off
    sent = resume_off
    while off < len(data):
        n = chunk_max
        if cut_at is not None and off + n > cut_at:
            n = cut_at - off
        if off + n > len(data):
            n = len(data) - off
        if n <= 0:
            break
        em.chunk(tid, off, data[off:off + n])
        off += n
        sent += n
        if cut_at is not None and off >= cut_at:
            return action, resume_off, sent, None      # caller cuts the socket
    _, res, _ = em.end_file(tid, sent, rx.OK, want_sha)
    return action, resume_off, sent, res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--keep", action="store_true", help="keep the temp out dir")
    ap.add_argument("--big", action="store_true",
                    help="also stream the 16 MB System fixture")
    args = ap.parse_args()

    # The layouts the emitter uses must be the ones the C header declares.
    problems = rx.check_sizes_against_header(
        os.path.join(HERE, "..", "include", "nx2_romfs_wire.h"))
    check("layouts match include/nx2_romfs_wire.h", not problems, "; ".join(problems))
    if problems:
        return 1

    fixtures = FIXTURES if args.big else FIXTURES[:1]
    fixtures = [(n, rel, p) for (n, rel, p) in fixtures if os.path.exists(p)]
    if not fixtures:
        print("no fixture available", file=sys.stderr)
        return 1

    out_dir = tempfile.mkdtemp(prefix="nx2rf_loopback_")
    os.makedirs(os.path.join(out_dir, "sysprog"), exist_ok=True)
    # Seed the manifest with the real one: the test then proves the receiver
    # rewrites it in the format the 68 existing rows already use.
    if os.path.exists(REAL_MANIFEST):
        shutil.copyfile(REAL_MANIFEST, os.path.join(out_dir, "sysprog", "manifest.txt"))
    log_path = os.path.join(out_dir, "rx.log")

    srv = Server(out_dir, log_path)
    srv.start()
    print("out dir: %s   port %d" % (out_dir, srv.port), flush=True)

    try:
        # 1. handshake + version negotiation
        em = Emitter(srv.port)
        ver, res, banner = em.hello()
        check("handshake HELLO/HELLO_ACK", ver == rx.VERSION and res == rx.OK, banner)
        em.log("simulated console says hello")
        em.close()
        time.sleep(0.3)

        # 2. version mismatch must be reported, not accepted
        em = Emitter(srv.port)
        try:
            ver, res, banner = em.hello(version=99)
            ok, detail = res == rx.ERR_VERSION, "ack result=%s" % rx.RESULT_NAMES.get(res, res)
        except AssertionError as exc:
            ok, detail = False, str(exc)
        check("protocol version 99 refused", ok, detail)
        em.close()
        time.sleep(0.3)

        # 3. full transfer of each fixture, then verify bytes and SHA
        em = Emitter(srv.port)
        em.hello()
        total = 0
        for _, rel, path in fixtures:
            data = open(path, "rb").read()
            tid = int(os.path.basename(path).split(".")[0], 16)
            action, _, sent, res = stream_file(em, tid, 0x5c0077c6, rel, data, 1 << 20)
            em.manifest_row(tid, 0x5c0077c6, rel, len(data),
                            hashlib.sha256(data).hexdigest())
            total += sent
            stored = os.path.join(out_dir, rel)
            same = os.path.exists(stored) and open(stored, "rb").read() == data
            check("full stream %s (%d MB)" % (rel, len(data) // (1 << 20)),
                  action == rx.ACT_DUMP and res == rx.OK and same,
                  "action=%s ack=%s bytes=%d" % (action, rx.RESULT_NAMES.get(res, res), sent))
        ack = em.run_end(len(fixtures), len(fixtures), total)
        check("RUN_END_ACK stored=%d" % len(fixtures), ack[0] == len(fixtures),
              "stored=%d skipped=%d partial=%d failed=%d bytes=%d" % ack[:5])
        em.close()
        time.sleep(0.3)

        # 4. re-sending an identical file must SKIP at zero payload cost
        name, rel, path = fixtures[0]
        data = open(path, "rb").read()
        tid = int(name.split(".")[0], 16)
        em = Emitter(srv.port)
        em.hello()
        action, _, sent, res = stream_file(em, tid, 0x5c0077c6, rel, data, 1 << 20)
        check("identical file skipped, 0 bytes on the wire",
              action == rx.ACT_SKIP and sent == 0 and res == rx.OK,
              "action=%s bytes=%d ack=%s" % (action, sent, rx.RESULT_NAMES.get(res, res)))
        em.run_end(1, 1, 0)
        em.close()
        time.sleep(0.3)

        # 5. skip with a DIFFERENT digest must be reported (never silent)
        em = Emitter(srv.port)
        em.hello()
        bogus = hashlib.sha256(b"not the console copy").digest()
        action, _, sent, res = stream_file(em, tid, 0x5c0077c6, rel, data, 1 << 20, sha=bogus)
        check("skip digest mismatch reported", action == rx.ACT_SKIP and res == rx.ERR_SHA,
              "action=%s ack=%s" % (action, rx.RESULT_NAMES.get(res, res)))
        em.run_end(1, 0, 0)
        em.close()
        time.sleep(0.3)

        # 6. cut mid-transfer, then resume at the exact offset
        cut = len(data) // 3
        em = Emitter(srv.port)
        em.hello()
        action, _, sent, _ = stream_file(em, tid, 0x5c0077c6, rel + ".cut", data,
                                         1 << 20, cut_at=cut)
        em.close()                    # hard cut, no FILE_END
        time.sleep(0.4)
        part = os.path.join(out_dir, rel + ".cut.part")
        check("cut leaves .part of %d bytes" % sent,
              os.path.exists(part) and os.path.getsize(part) == sent,
              "on disk=%s" % (os.path.getsize(part) if os.path.exists(part) else "none"))

        em = Emitter(srv.port)
        em.hello()
        action2, resume_off, sent2, res2 = stream_file(em, tid, 0x5c0077c6,
                                                       rel + ".cut", data, 1 << 20)
        final = os.path.join(out_dir, rel + ".cut")
        check("resume at the right offset and rebuilds the file",
              action2 == rx.ACT_RESUME and resume_off == cut and res2 == rx.OK
              and os.path.exists(final) and open(final, "rb").read() == data,
              "action=%s resume_off=%d wire_bytes=%d ack=%s"
              % (action2, resume_off, sent2, rx.RESULT_NAMES.get(res2, res2)))
        em.run_end(1, 1, sent2)
        em.close()
        time.sleep(0.3)

        # 7. size mismatch must be reported and never promoted
        em = Emitter(srv.port)
        em.hello()
        short = data[: len(data) - 4096]
        action, _, sent, res = stream_file(em, tid, 0x5c0077c6, rel + ".badsize",
                                           short, 1 << 20, sha=hashlib.sha256(data).digest())
        # declared size was len(short) so the sizes agree; force a real mismatch:
        em.sock.close()
        time.sleep(0.3)
        em = Emitter(srv.port)
        em.hello()
        action, result, resume_off = em.begin_file(tid, 0, rel + ".badsize2",
                                                   len(data), b"")
        payload = data[: 1 << 20]
        em.chunk(tid, 0, payload)
        _, res, _ = em.end_file(tid, len(payload), rx.OK, hashlib.sha256(payload).digest())
        check("size mismatch reported (ERR_SIZE)", res == rx.ERR_SIZE,
              "declared=%d sent=%d ack=%s" % (len(data), len(payload),
                                              rx.RESULT_NAMES.get(res, res)))
        em.run_end(1, 0, len(payload))
        em.close()
        time.sleep(0.3)

        # 8. streamed SHA disagreement must not overwrite a good copy. The name
        # has a complete file on disk but no manifest row, so the receiver
        # streams the newcomer to `<name>.incoming` instead of taking SKIP.
        keep_name = "sysprog/040000000000100c.romfs.keep"
        em = Emitter(srv.port)
        em.hello()
        action, _, sent, res = stream_file(em, tid, 0, keep_name, data, 1 << 20)
        em.run_end(1, 1, sent)
        em.close()
        time.sleep(0.3)
        good = os.path.join(out_dir, keep_name)
        good_sha = hashlib.sha256(open(good, "rb").read()).hexdigest()

        em = Emitter(srv.port)
        em.hello()
        mutated = bytearray(data)
        mutated[1024] ^= 0xFF
        # The console declares the digest of the copy it *thinks* it is sending
        # (the good digest) while the bytes on the wire are corrupted: the
        # receiver must notice the disagreement and refuse to replace the file.
        action, result, resume_off = em.begin_file(tid, 0, keep_name, len(mutated),
                                                   hashlib.sha256(bytes(data)).digest())
        off = resume_off
        while off < len(mutated):
            n = min(1 << 20, len(mutated) - off)
            em.chunk(tid, off, bytes(mutated[off:off + n]))
            off += n
        _, res, _ = em.end_file(tid, len(mutated), rx.OK,
                                hashlib.sha256(bytes(data)).digest())
        now_sha = hashlib.sha256(open(good, "rb").read()).hexdigest()
        mismatch = os.path.exists(good + ".incoming.mismatch")
        check("streamed SHA mismatch refused, good copy untouched",
              res == rx.ERR_SHA and now_sha == good_sha and mismatch,
              "action=%s ack=%s kept_copy_sha=%s incoming.mismatch=%s"
              % (action, rx.RESULT_NAMES.get(res, res), now_sha[:16], mismatch))
        em.run_end(1, 0, len(mutated))
        em.close()
        time.sleep(0.3)

        # 9. chunk at the wrong offset must be NACKed
        em = Emitter(srv.port)
        em.hello()
        em.begin_file(tid, 0, rel + ".offset", 1 << 20, b"")
        em.chunk(tid, 4096, b"\x00" * 4096)          # receiver expects 0
        got_nack = False
        try:
            ftype, _, body = recv_frame(em.sock)
            got_nack = ftype == rx.FRAME_NACK and rx.NACK.unpack(body)[0] == rx.ERR_OFFSET
        except (rx.ProtocolError, OSError):
            got_nack = True
        check("bad chunk offset NACKed", got_nack)
        em.close()
        time.sleep(0.3)

        # 10. manifest format still matches the console one
        rows_new = [l for l in open(os.path.join(out_dir, "sysprog", "manifest.txt"),
                                    encoding="utf-8").read().splitlines()
                    if l and not l.startswith("#")]
        rows_old = [l for l in open(REAL_MANIFEST, encoding="utf-8").read().splitlines()
                    if l and not l.startswith("#")] if os.path.exists(REAL_MANIFEST) else []
        fmt_ok = all(len(r.split("\t")) == 6 for r in rows_new)
        head_ok = (open(os.path.join(out_dir, "sysprog", "manifest.txt"),
                        encoding="utf-8").read().splitlines()[:2] == rx.MANIFEST_HEADER)
        check("manifest rows keep the 6-field tab format (%d rows)" % len(rows_new),
              fmt_ok and head_ok,
              "existing rows preserved=%d" % (sum(1 for r in rows_old if r in rows_new)))
        check("manifest gained the streamed rows",
              any("040000000000100c.romfs" in r for r in rows_new))

        nlog = sum(1 for _ in open(log_path, encoding="utf-8")) if os.path.exists(log_path) else 0
        check("receiver log written (%d lines)" % nlog, nlog > 20)
        check("sessions served", srv.sessions >= 8, "sessions=%d" % srv.sessions)
    finally:
        srv.shutdown()
        if args.keep:
            print("kept %s" % out_dir)
        else:
            shutil.rmtree(out_dir, ignore_errors=True)

    failed = [n for (n, ok, _) in results if not ok]
    print("\n%d/%d checks passed" % (len(results) - len(failed), len(results)))
    if failed:
        print("FAILED: " + ", ".join(failed))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
