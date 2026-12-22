#!/usr/bin/env python3
"""Decompress Switch 2 NSO0s (psc, LogManager.Prod, jpegdec), generate C metadata and a 32x32 test JPEG."""
import io
import os
from pathlib import Path
import struct
import sys
from PIL import Image

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parent
DUMP_DIR = Path(os.environ.get("NX2_DUMP_DIR", str(REPO_ROOT / "dump")))
BOOT_DIR = Path(os.environ.get("NX2_BOOT_DIR", str(REPO_ROOT / "boot_cache")))

sys.path.insert(0, str(SCRIPT_DIR))
import nso_decompress

SYSMODULES = [
    ("psc", "0400000000000021", "psc", 0x80000000, 6),
    ("lm", "0400000000000015", "LogManager", 0x81000000, 7),
    ("jpegdec", "040000000000003c", "jpegdec", 0x82000000, 4),
    ("gsvm", "0400000000000080", "gsvm", 0x83000000, 5),
    ("settings", "0400000000000009", "settings", 0x84000000, 6),
    ("bsdsocket", "0400000000000012", "bsdsocket", 0x88000000, 7),
    ("ngc", "0400000000000050", "ngc", 0x8c000000, 0),
    ("ro", "0400000000000037", "ro", 0x8d000000, 1),
    ("glue", "0400000000000031", "glue", 0x8e000000, 2),
    ("erpt", "040000000000002b", "erpt", 0x90000000, 0),
    ("ssl", "0400000000000024", "ssl", 0x92000000, 1),
    ("es", "0400000000000033", "es", 0x94000000, 3),
    ("pgl", "0400000000000042", "pgl", 0x95000000, 2),
    ("boot2", "0400000000000008", "boot2", 0x95800000, 5),
    ("ns", "040000000000001f", "ns", 0x96000000, 4),
    ("sdb", "0400000000000039", "sdb", 0x97000000, 6),
    ("nifm", "040000000000000f", "nifm", 0x97400000, 7),
    ("account", "040000000000001e", "account", 0x97800000, 0),
    ("npns", "040000000000002f", "npns", 0x98000000, 1),
    ("bcat", "040000000000000c", "bcat", 0x98400000, 2),
    ("pctl", "040000000000002e", "pctl", 0x98c00000, 5),
    ("nim", "0400000000000025", "nim", 0x99000000, 4),
    ("friends", "040000000000000e", "friends", 0x99800000, 5),
    ("eupld", "0400000000000030", "eupld", 0x9a000000, 6),
    ("ldn", "0400000000000018", "ldn", 0x9a400000, 7),
    ("htc", "040000000000b240", "htc.stub", 0x9a800000, 0),
    ("capsrv2", "0400000000000071", "capsrv2", 0xa0000000, 6),
    ("capsrv", "0400000000000022", "capsrv", 0x9ac00000, 1),
    ("grc", "0400000000000035", "grc", 0x9b400000, 2),
    ("olsc", "040000000000003e", "olsc", 0x9bc00000, 4),
    ("migration", "040000000000003a", "migration", 0x9c800000, 4),
    ("imf",       "0400000000000047", "imf",       0x9d000000, 7),
    ("speech",    "0400000000000088", "speech",    0xa8000000, 0),
    ("nfc",       "0400000000000020", "nfc",       0x9d400000, 1),
    ("capmtp",    "040000000000001b", "capmtp",    0x9d800000, 2),
    ("fatal",     "0400000000000034", "fatal",     0x9dc00000, 5),
    ("adraw",     "0400000000000072", "adraw",     0x9e000000, 5),
    ("omm",       "0400000000000045", "omm",       0x9e400000, 6),
    ("am",        "0400000000000023", "am",        0xa9000000, 7),
    ("eclct",     "0400000000000032", "eclct",     0xaa000000, 0),
    ("lrp",       "040000000000004d", "lrp",       0xaa400000, 6),
    ("cmptldr",   "0400000000000052", "cmptldr",   0xab400000, 1),
    # SystemProgram applets (04...10xx): autostart=False, launched on demand
    # through pm:shell LaunchProgram -> nx2:ldr cmd=0 dyn_create (see
    # nx2_loader nx2:ldr server). code_address slots are per-process VAs, kept
    # 32 MiB apart (largest applet image ~24 MiB) for debug disambiguation.
    ("qlaunch",   "0400000000001000", "System",    0xac000000, 6, False),
    ("overlay",   "040000000000100c", "Overlay",   0xae000000, 5, False),
    ("setting",   "040000000000100e", "Setting",   0xb0000000, 4, False),
    ("pin",       "0400000000001001", "Pin",         0xb0400000, 0, False),
    ("controller", "0400000000001003", "Controller", 0xb2400000, 1, False),
    ("viewer",    "0400000000001005", "Viewer",      0xb4400000, 2, False),
    ("acct_app",  "0400000000001007", "Account",     0xb6400000, 3, False),
    ("texteditor", "0400000000001008", "TextEditor", 0xb8400000, 4, False),
    ("miiedit",   "0400000000001009", "MiiEdit",     0xba400000, 3, False),
    ("album",     "040000000000100d", "Album",       0xbc400000, 6, False),
    ("libapoff",  "040000000000100f", "LibAppletOff", 0xbe400000, 7, False),
    ("mypage",    "0400000000001013", "MyPage",      0xc0400000, 0, False),
    ("maintenance", "0400000000001015", "Maintenance", 0xc2400000, 1, False),
    ("nxswkbd",   "0400000000001041", "NxSwkbd",     0xc4400000, 2, False),
    ("systemweb", "0400000000001042", "SystemWeb",   0xc6400000, 3, False),
    ("libapweb",  "0400000000001043", "LibAppletWeb", 0xc8400000, 4, False),
    ("news",      "0400000000001045", "News",        0xca400000, 2, False),
    ("splay",     "0400000000001048", "Splay",       0xcc400000, 6, False),
    ("libapoff2", "040000000000104b", "LibAppletOff", 0xce400000, 7, False),
    ("questsa",   "040000000000104c", "QuestSA",     0xd0400000, 0, False),
    ("hdr",       "040000000000104d", "Hdr",         0xd2400000, 1, False),
    ("vgc",       "0400000000001054", "Vgc",         0xd4400000, 2, False),
]

EXEFS_PACK_PATH = str(BOOT_DIR / "exefs_pack.bin")
EXEFS_PACK_MAGIC = 0x3258454E  # "NEX2"
EXEFS_PACK_HDR_SZ = 0x1000
EXEFS_PACK_MAX_ENTRIES = 128
EXEFS_PACK_MAX_SZ = 0x28000000  # 640 MiB (must match nx2_loader EXEFS_PACK_SIZE)


def align_up(val, align):
    return (val + align - 1) & ~(align - 1)


def adapt_kac_entry(k, core_id):
    if k == 0xFFFFFFFF:
        return k
    tz = (k ^ (k + 1)).bit_length() - 1
    val = k >> (tz + 1)
    if tz == 3:
        # CorePriority: preserve single-core mask (63..63) as core_id..core_id so
        # svcGetInfo(CoreMask) is a power of 2 (required by friends 0x1da24..0x1da34).
        lowest_prio = val & 0x3F
        highest_prio = (val >> 6) & 0x3F
        orig_lc = (val >> 12) & 0xFF
        orig_hc = (val >> 20) & 0xFF
        if orig_lc == orig_hc:
            new_lc, new_hc = core_id, core_id
        else:
            new_lc, new_hc = 0, 7
        new_val = lowest_prio | (highest_prio << 6) | (new_lc << 12) | (new_hc << 20)
        return (new_val << 4) | 0x7
    if tz == 14:
        # KernelVersion: adapt 27.0 -> 12.0 for Mesosphere compatibility
        new_val = (12 << 4) | 0
        return (new_val << 15) | 0x3FFF
    return k


def prepare_sysmodule(sym, tid, proc_name, code_addr, core_id, out_dir, autostart=True):
    exefs_dir = DUMP_DIR / "nx2_exefs_dump" / tid
    main_path = exefs_dir / "main"
    if not main_path.is_file():
        raise FileNotFoundError(
            f"Missing Switch 2 ExeFS dump for {sym} ({tid}): {main_path}\n"
            f"Set NX2_DUMP_DIR to your Switch 2 dump directory."
        )
    with open(main_path, "rb") as f:
        nso = f.read()
    magic, _, _, flags = struct.unpack_from("<4sIII", nso, 0)
    assert magic == b"NSO0", f"Bad NSO magic for {sym}: {magic!r}"

    t_off, t_mem, t_sz = struct.unpack_from("<III", nso, 0x10)
    r_off, r_mem, r_sz = struct.unpack_from("<III", nso, 0x20)
    d_off, d_mem, d_sz, bss_sz = struct.unpack_from("<IIII", nso, 0x30)
    t_csz, r_csz, d_csz = struct.unpack_from("<III", nso, 0x60)

    text = nso_decompress.lz4_block(nso[t_off : t_off + t_csz], t_sz) if (flags & 1) else nso[t_off : t_off + t_sz]
    rodata = nso_decompress.lz4_block(nso[r_off : r_off + r_csz], r_sz) if (flags & 2) else nso[r_off : r_off + r_sz]
    data = nso_decompress.lz4_block(nso[d_off : d_off + d_csz], d_sz) if (flags & 4) else nso[d_off : d_off + d_sz]

    init_sz = d_mem + d_sz
    total_sz = align_up(d_mem + d_sz + bss_sz, 0x1000)
    text_sz = align_up(t_sz, 0x1000)
    ro_sz = align_up(r_sz, 0x1000)
    rw_sz = total_sz - d_mem
    assert t_mem == 0 and text_sz <= r_mem and r_mem + ro_sz <= d_mem

    image = bytearray(init_sz)
    image[t_mem : t_mem + len(text)] = text
    image[r_mem : r_mem + len(rodata)] = rodata
    image[d_mem : d_mem + len(data)] = data

    img_path = f"{out_dir}/nx2_{sym}.bin"
    with open(img_path, "wb") as f:
        f.write(image)

    with open(f"{exefs_dir}/main.npdm", "rb") as f:
        npdm = f.read()
    assert npdm[:4] == b"META"
    main_prio = npdm[0x0E]
    stack_size = align_up(struct.unpack_from("<I", npdm, 0x1C)[0], 0x1000)

    aci_off = npdm.find(b"ACI0")
    assert aci_off > 0
    prog_id = struct.unpack_from("<Q", npdm, aci_off + 0x10)[0]
    sac_off, sac_sz, kac_off, kac_sz = struct.unpack_from("<4I", npdm, aci_off + 0x28)
    sac = npdm[aci_off + sac_off : aci_off + sac_off + sac_sz]
    kacs_raw = [k[0] for k in struct.iter_unpack("<I", npdm[aci_off + kac_off : aci_off + kac_off + kac_sz])]
    kacs = [adapt_kac_entry(k, core_id) for k in kacs_raw]

    print(
        f"Prepared {img_path}: init={init_sz:#x} B total={total_sz:#x} B "
        f"pid=0x{prog_id:016x} prio={main_prio} core={core_id} stack={stack_size:#x} sac_len={len(sac)}"
    )
    return {
        "sym": sym,
        "proc_name": proc_name,
        "prog_id": prog_id,
        "code_addr": code_addr,
        "text_off": t_mem,
        "text_sz": text_sz,
        "ro_off": r_mem,
        "ro_sz": ro_sz,
        "rw_off": d_mem,
        "rw_sz": rw_sz,
        "init_sz": init_sz,
        "total_sz": total_sz,
        "main_prio": main_prio,
        "core_id": core_id,
        "stack_size": stack_size,
        "sac": sac,
        "kacs": kacs,
        "autostart": autostart,
    }


def make_test_jpeg():
    img = Image.new("RGB", (32, 32))
    px = img.load()
    for y in range(32):
        for x in range(32):
            if x < 16 and y < 16:
                px[x, y] = (220, 40, 20)
            elif x >= 16 and y < 16:
                px[x, y] = (30, 200, 40)
            elif x < 16 and y >= 16:
                px[x, y] = (30, 60, 220)
            else:
                px[x, y] = (240, 240, 240)
    buf = io.BytesIO()
    img.save(buf, format="JPEG", subsampling=2, quality=95)
    return buf.getvalue()


def main():
    out_dir = str(REPO_ROOT / "hle" / "build")
    os.makedirs(out_dir, exist_ok=True)

    metas = [
        prepare_sysmodule(
            *spec[:5], out_dir,
            autostart=(True if (os.environ.get("NX2_AUTOSTART_HOME")
                                and spec[1] == "0400000000001000")
                       else (spec[5] if len(spec) > 5 else True))
        )
        for spec in (sorted(SYSMODULES, key=lambda s: (0 if s[0] in ("psc", "lm") else
                        1 if (os.environ.get("NX2_AUTOSTART_HOME")
                              and s[1] == "0400000000001000") else 2)))
    ]
    jpeg_bytes = make_test_jpeg()
    print(f"Generated 32x32 test JPEG: {len(jpeg_bytes)} bytes")

    # NRO userland test app + applet_host SystemApplet NRO harness.
    NRO_PROGRAM_ID = 0x0100000000010000
    HOST_NRO_ID = 0x0400000000001FFF
    nro_path = str(REPO_ROOT / "hle" / "nro_test" / "nro_test.nro")
    host_nro_path = str(REPO_ROOT / "hle" / "applet_host" / "applet_host.nro")
    with open(nro_path, "rb") as f:
        nro_bytes = f.read()
    with open(host_nro_path, "rb") as f:
        host_nro_bytes = f.read()
    for path, nbytes in ((nro_path, nro_bytes), (host_nro_path, host_nro_bytes)):
        hdr = struct.unpack_from("<III", nbytes, 0x10)
        bss_sz = struct.unpack_from("<I", nbytes, 0x38)[0]
        assert hdr[0] == 0x304F524E, f"bad NRO magic in {path}: {hdr[0]:#x}"
        assert len(nbytes) >= hdr[2], f"NRO truncated: {path}"
        print(f"Packed NRO: {path}: {len(nbytes)} bytes (size={hdr[2]:#x}, bss={bss_sz:#x})")

    total_entries = len(metas) + 2
    assert total_entries <= EXEFS_PACK_MAX_ENTRIES
    assert 8 + total_entries * 24 <= 0x800, "exefs_pack TOC collides with 0x800 launch area"
    cur_off = EXEFS_PACK_HDR_SZ
    pack_hdr = bytearray(EXEFS_PACK_HDR_SZ)
    struct.pack_into("<II", pack_hdr, 0, EXEFS_PACK_MAGIC, total_entries)
    pack_blobs = []
    for i, m in enumerate(metas):
        img_path = f"{out_dir}/nx2_{m['sym']}.bin"
        with open(img_path, "rb") as f:
            blob = f.read()
        assert len(blob) == m["init_sz"]
        m["pack_offset"] = cur_off
        struct.pack_into("<QQQ", pack_hdr, 8 + i * 24, m["prog_id"], cur_off, len(blob))
        pack_blobs.append((cur_off, blob))
        cur_off = align_up(cur_off + len(blob), 16)
    nro_off = cur_off
    struct.pack_into("<QQQ", pack_hdr, 8 + len(metas) * 24, NRO_PROGRAM_ID, nro_off, len(nro_bytes))
    pack_blobs.append((nro_off, nro_bytes))
    cur_off = align_up(cur_off + len(nro_bytes), 16)

    host_off = cur_off
    struct.pack_into("<QQQ", pack_hdr, 8 + (len(metas) + 1) * 24, HOST_NRO_ID, host_off, len(host_nro_bytes))
    pack_blobs.append((host_off, host_nro_bytes))
    cur_off = align_up(cur_off + len(host_nro_bytes), 16)

    # Harness launch metadata at header offset 0x800..0xFFF.
    launch_mode = os.environ.get("NX2_LAUNCH_MODE", "lpx")
    spec_path = os.environ.get("NX2_APPLET_SPEC", "")
    launch_list_path = os.environ.get("NX2_LAUNCH_LIST", f"{out_dir}/launch_list.txt")
    tids = []
    if os.path.exists(launch_list_path):
        with open(launch_list_path) as f:
            for line in f:
                line = line.strip()
                if line and not line.startswith("#"):
                    tids.append(int(line, 16))

    if launch_mode == "am_lib" and spec_path and os.path.exists(spec_path):
        import json
        spec = json.load(open(spec_path))
        arg_bytes = bytes.fromhex(spec.get("arg_hex", ""))
        assert len(arg_bytes) <= 0x400, "arg_data exceeds 0x400"
        struct.pack_into(
            "<6I",
            pack_hdr,
            0x800,
            0x3141434C,  # "LCA1"
            int(spec["applet_id"]),
            int(spec.get("la_version", 1)),
            int(spec.get("la_mode", 0)),
            int(spec.get("action", 0)),
            len(arg_bytes),
        )
        if arg_bytes:
            pack_hdr[0x800 + 24 : 0x800 + 24 + len(arg_bytes)] = arg_bytes
        print(f"Launch spec LCA1: applet_id=0x{int(spec['applet_id']):x} ver={spec.get('la_version', 1)} arg_sz={len(arg_bytes)}")
    elif launch_mode == "maint":
        swap_tid = tids[0] if tids else 0
        struct.pack_into("<IIQ", pack_hdr, 0x800, 0x4D48434C, 0, swap_tid)  # "LCHM"
        print(f"Launch mode LCHM (maintenance) swap_tid=0x{swap_tid:016x}")
    elif launch_mode == "sys_swap" and tids:
        struct.pack_into("<IIQ", pack_hdr, 0x800, 0x5753434C, 0, tids[0])  # "LCSW"
        print(f"Launch mode LCSW (sys_swap) tid=0x{tids[0]:016x}")
    elif tids:
        assert 8 + len(tids) * 8 + 8 <= 0x800, "launch list overruns reserved header area"
        magic = 0x3153434C if launch_mode == "spawn" else 0x3148434C
        struct.pack_into("<II", pack_hdr, 0x800, magic, len(tids))
        for i, tid in enumerate(tids):
            struct.pack_into("<Q", pack_hdr, 0x808 + i * 8, tid)
        print(f"Launch list: {len(tids)} tids from {launch_list_path}")

    assert cur_off <= EXEFS_PACK_MAX_SZ, f"exefs_pack too large: {cur_off:#x}"
    os.makedirs(os.path.dirname(EXEFS_PACK_PATH), exist_ok=True)
    with open(EXEFS_PACK_PATH, "wb") as out:
        out.write(pack_hdr)
        written = EXEFS_PACK_HDR_SZ
        for off, blob in pack_blobs:
            if off > written:
                out.write(b"\x00" * (off - written))
                written = off
            out.write(blob)
            written += len(blob)
        if cur_off > written:
            out.write(b"\x00" * (cur_off - written))
    print(f"Wrote {EXEFS_PACK_PATH}: {len(metas)} entries, {cur_off:#x} ({cur_off} B)")

    lines = [
        "#pragma once",
        "#include <stdbool.h>",
        "#include <stddef.h>",
        "#include <switch/types.h>",
        "",
        "typedef struct {",
        "    const char *name;",
        "    u64 program_id;",
        "    u64 code_address;",
        "    u64 text_off, text_sz;",
        "    u64 ro_off, ro_sz;",
        "    u64 rw_off, rw_sz;",
        "    u64 init_sz, total_sz;",
        "    u64 pack_offset;",
        "    s32 main_prio;",
        "    s32 core_id;",
        "    u32 stack_size;",
        "    const u8 *sac;",
        "    size_t sac_sz;",
        "    const u32 *kac;",
        "    u32 kac_count;",
        "    bool autostart;",
        "} Nx2SysmoduleDesc;",
        "",
    ]

    for m in metas:
        sym = m["sym"]
        sac_c = ", ".join(f"0x{b:02x}" for b in m["sac"])
        kac_c = ", ".join(f"0x{k:08x}U" for k in m["kacs"])
        lines.append(f"static const u8 g_nx2_{sym}_sac[] = {{ {sac_c} }};")
        lines.append(f"static const u32 g_nx2_{sym}_kac[] = {{ {kac_c} }};")
        lines.append("")

    lines.append(f"#define NX2_SYSMODULE_COUNT {len(metas)}")
    lines.append("static const Nx2SysmoduleDesc g_nx2_sysmodules[NX2_SYSMODULE_COUNT] = {")
    for m in metas:
        sym = m["sym"]
        lines.extend([
            "    {",
            f'        .name = "{m["proc_name"]}",',
            f'        .program_id = 0x{m["prog_id"]:016x}ULL,',
            f'        .code_address = 0x{m["code_addr"]:x}ULL,',
            f'        .text_off = 0x{m["text_off"]:x}ULL, .text_sz = 0x{m["text_sz"]:x}ULL,',
            f'        .ro_off = 0x{m["ro_off"]:x}ULL, .ro_sz = 0x{m["ro_sz"]:x}ULL,',
            f'        .rw_off = 0x{m["rw_off"]:x}ULL, .rw_sz = 0x{m["rw_sz"]:x}ULL,',
            f'        .init_sz = 0x{m["init_sz"]:x}ULL, .total_sz = 0x{m["total_sz"]:x}ULL,',
            f'        .pack_offset = 0x{m["pack_offset"]:x}ULL,',
            f'        .main_prio = {m["main_prio"]},',
            f'        .core_id = {m["core_id"]},',
            f'        .stack_size = 0x{m["stack_size"]:x}U,',
            f'        .sac = g_nx2_{sym}_sac, .sac_sz = sizeof(g_nx2_{sym}_sac),',
            f'        .kac = g_nx2_{sym}_kac, .kac_count = {len(m["kacs"])}U,',
            f'        .autostart = {"true" if m["autostart"] else "false"},',
            "    },",
        ])
    lines.append("};")
    lines.append("")
    lines.append("#define NX2_TEST_JPEG_W 32U")
    lines.append("#define NX2_TEST_JPEG_H 32U")
    lines.append("static const u8 g_test_jpeg[] = {")
    for i in range(0, len(jpeg_bytes), 16):
        chunk = ", ".join(f"0x{b:02x}" for b in jpeg_bytes[i : i + 16])
        lines.append(f"    {chunk},")
    lines.append("};")

    hdr_path = f"{out_dir}/nx2_meta.h"
    with open(hdr_path, "w") as f:
        f.write("\n".join(lines) + "\n")
    print(f"Wrote {hdr_path}")


if __name__ == "__main__":
    main()
