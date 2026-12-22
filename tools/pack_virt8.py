#!/usr/bin/env python3
"""Build /tmp/nxboot/mesosphere_virt8.bin from 8-core Mesosphere qemu_virt + Switch 2 HLE KIPs.

--pm-kip / --out let the bench boot an alternate pm_nx2 build (for example the
HLE_LOG_LEVEL=0 variant) without touching the default bundle.
"""
import argparse
import os
from pathlib import Path
import sys

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parent
BOOT_DIR = Path(os.environ.get("NX2_BOOT_DIR", str(REPO_ROOT / "boot_cache")))
MESO_DIR = Path(os.environ.get("NX2_MESO_DIR", str(REPO_ROOT / "third_party" / "Atmosphere" / "mesosphere")))

sys.path.insert(0, str(SCRIPT_DIR))
import pack_package2


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(BOOT_DIR / "mesosphere_virt8.bin"))
    ap.add_argument("--pm-kip", default=str(REPO_ROOT / "hle" / "pm_nx2" / "pm_nx2.kip"),
                    help="pm_nx2 KIP to embed (alternate HLE_LOG_LEVEL builds)")
    ap.add_argument("--fs-kip", default=str(REPO_ROOT / "hle" / "fs_nx2" / "fs_nx2.kip"),
                    help="fs_nx2 KIP to embed (e.g. fs_nx2_audit.kip for the file-access audit boot)")
    ap.add_argument("--loader-kip", default=str(REPO_ROOT / "hle" / "nx2_loader" / "nx2_loader.kip"),
                    help="nx2_loader KIP to embed (e.g. nx2_loader_audit.kip)")
    args = ap.parse_args()

    kernel_path = str(MESO_DIR / "kernel" / "out" / "qemu_virt_arm64_armv8a" / "debug" / "kernel.bin")
    ldr_path = str(MESO_DIR / "kernel_ldr" / "out" / "qemu_virt_arm64_armv8a" / "debug" / "kernel_ldr.bin")

    kip_paths = [
        ("sm_nx2", str(REPO_ROOT / "hle" / "sm_nx2" / "sm_nx2.kip")),
        ("fs_nx2", args.fs_kip),
        ("pm_nx2", args.pm_kip),
        ("nx2loader", args.loader_kip),
    ]
    kips = []
    for name, path in kip_paths:
        with open(path, "rb") as f:
            blob = f.read()
        assert blob[:4] == b"KIP1", f"Bad KIP1 magic for {name}"
        kips.append(blob)

    target_fw = (23 << 24) | (0 << 16) | (1 << 8)
    payload = pack_package2.build_mesosphere_payload(ldr_path, kernel_path, kips, target_fw)
    assert len(payload) <= 12 * 1024 * 1024, f"Payload too large: {len(payload):#x}"

    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    with open(args.out, "wb") as f:
        f.write(payload)

    print(f"Wrote {args.out}: {len(payload):#x} ({len(payload)} B) with {[n for n, _ in kip_paths]}"
          f" (pm_kip={args.pm_kip})")


if __name__ == "__main__":
    main()
