#!/usr/bin/env python3
"""Helpers to bundle Atmosphère Mesosphere kernel, kernel_ldr, and INI1 KIP1 modules."""
import struct


def align_up(val: int, align: int) -> int:
    return (val + align - 1) & ~(align - 1)


def build_mesosphere_payload(
    kernel_ldr_path: str,
    kernel_path: str,
    kip_blobs: list[bytes],
    target_fw: int,
) -> bytes:
    with open(kernel_ldr_path, "rb") as f:
        kernel_ldr = f.read()
    with open(kernel_path, "rb") as f:
        kernel = f.read()

    assert kernel[4:8] == b"MSS1", f"Bad MSS1 magic in {kernel_path}"
    meta_off = struct.unpack_from("<I", kernel, 8)[0]
    bss_start, bss_end, kernel_end = struct.unpack_from("<III", kernel, meta_off + 0x2C)
    bss_start += meta_off + 0x14
    bss_end += meta_off + 0x14
    kernel_end += meta_off + 0x14
    assert bss_end == kernel_end and len(kernel) <= kernel_end
    if len(kernel) < kernel_end:
        kernel += b"\x00" * (kernel_end - len(kernel))

    embedded_kips = b"".join(kip_blobs)
    ini_hdr = struct.pack("<4sIII", b"INI1", len(embedded_kips) + 0x10, len(kip_blobs), 0)
    ini_off = align_up(kernel_end, 0x1000)
    ini_end = ini_off + len(ini_hdr) + len(embedded_kips)
    ldr_off = align_up(ini_end, 0x1000)
    meso_end = align_up(ldr_off + len(kernel_ldr), 0x1000)

    out = bytearray(meso_end + 0x1000)
    out[0:meta_off] = kernel[0:meta_off]
    struct.pack_into("<QQI", out, meta_off, ini_off - meta_off, ldr_off - (meta_off + 8), target_fw)
    out[meta_off + 0x14 : len(kernel)] = kernel[meta_off + 0x14 :]
    out[ini_off : ini_off + len(ini_hdr)] = ini_hdr
    out[ini_off + len(ini_hdr) : ini_end] = embedded_kips
    out[ldr_off : ldr_off + len(kernel_ldr)] = kernel_ldr
    return bytes(out)
