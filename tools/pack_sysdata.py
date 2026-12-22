#!/usr/bin/env python3
"""Pack all Switch 2 sysdata/*.romfs (and sysprog/*.romfs) files into sysdata_pack.bin."""
import os
from pathlib import Path
import struct

REPO_ROOT = Path(__file__).resolve().parent.parent
DUMP_DIR = Path(os.environ.get("NX2_DUMP_DIR", str(REPO_ROOT / "dump")))
BOOT_DIR = Path(os.environ.get("NX2_BOOT_DIR", str(REPO_ROOT / "boot_cache")))

SYSDATA_DIR = DUMP_DIR / "nx2_romfs_dump" / "sysdata"
SYSPROG_DIR = DUMP_DIR / "nx2_romfs_dump" / "sysprog"
OUT_PATH = BOOT_DIR / "sysdata_pack.bin"
MAGIC = 0x32584E53  # "SNX2"
HEADER_SIZE = 0x1000
MAX_ENTRIES = 128
MAX_TOTAL_SIZE = 0x20000000  # 512 MiB


def align_up(v: int, align: int) -> int:
    return (v + align - 1) & ~(align - 1)


def main() -> None:
    by_id: dict[int, Path] = {}
    n_sysdata = 0
    for path in sorted(SYSDATA_DIR.glob("*.romfs")):
        by_id[int(path.stem, 16)] = path
        n_sysdata += 1
    n_sysprog = 0
    if SYSPROG_DIR.is_dir():
        for path in sorted(SYSPROG_DIR.glob("*.romfs")):
            by_id[int(path.stem, 16)] = path
            n_sysprog += 1

    files = [by_id[k] for k in sorted(by_id)]
    assert 0 < len(files) <= MAX_ENTRIES, f"Unexpected file count: {len(files)}"

    entries = []
    cur_off = HEADER_SIZE
    for path in files:
        data_id = int(path.stem, 16)
        size = path.stat().st_size
        entries.append((data_id, cur_off, size, path))
        cur_off = align_up(cur_off + size, 16)

    assert cur_off <= MAX_TOTAL_SIZE, f"Pack too large: {cur_off:#x} > {MAX_TOTAL_SIZE:#x}"

    OUT_PATH.parent.mkdir(parents=True, exist_ok=True)
    header = bytearray(HEADER_SIZE)
    struct.pack_into("<II", header, 0, MAGIC, len(entries))
    for i, (data_id, off, size, _) in enumerate(entries):
        struct.pack_into("<QQQ", header, 8 + i * 24, data_id, off, size)

    with OUT_PATH.open("wb") as out:
        out.write(header)
        written = HEADER_SIZE
        for data_id, off, size, path in entries:
            if off > written:
                out.write(b"\x00" * (off - written))
                written = off
            blob = path.read_bytes()
            assert len(blob) == size
            out.write(blob)
            written += size
        if cur_off > written:
            out.write(b"\x00" * (cur_off - written))

    print(
        f"Wrote {OUT_PATH}: {len(entries)} entries "
        f"(sysdata={n_sysdata}, sysprog={n_sysprog}), {cur_off:#x} ({cur_off / (1024 * 1024):.2f} MiB)"
    )


if __name__ == "__main__":
    main()
