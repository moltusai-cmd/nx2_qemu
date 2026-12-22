#!/usr/bin/env bash
# Build all NX2 QEMU HLE components.
# Usage: ./scripts/build_all.sh [--skip-qemu] [--skip-mesosphere] [--skip-gpu-host] [--dumpers-only]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export NX2_DUMP_DIR="${NX2_DUMP_DIR:-$REPO_ROOT/dump}"
export NX2_BOOT_DIR="${NX2_BOOT_DIR:-$REPO_ROOT/boot_cache}"
export NX2_MESO_DIR="${NX2_MESO_DIR:-$REPO_ROOT/third_party/Atmosphere/mesosphere}"
JOBS="$(nproc)"

SKIP_QEMU=0
SKIP_MESO=0
SKIP_GPU=0
DUMPERS_ONLY=0

for arg in "$@"; do
    case "$arg" in
        --skip-qemu) SKIP_QEMU=1 ;;
        --skip-mesosphere) SKIP_MESO=1 ;;
        --skip-gpu-host) SKIP_GPU=1 ;;
        --dumpers-only) DUMPERS_ONLY=1 ;;
        -h|--help)
            echo "Usage: $0 [--skip-qemu] [--skip-mesosphere] [--skip-gpu-host] [--dumpers-only]"
            exit 0
            ;;
        *) echo "Unknown argument: $arg" >&2; exit 1 ;;
    esac
done

# 1. Switch 2 Dumper NROs (requires devkitPro + libounce)
if [[ -d "$DEVKITPRO/libounce" ]]; then
    echo "[build] Building Switch 2 dumper NROs..."
    make -C "$REPO_ROOT/dumpers/nx2-fw-dumper" -j"$JOBS"
    make -C "$REPO_ROOT/dumpers/nx2-romfs-dumper" -j"$JOBS"
else
    echo "[build] Skipping dumper NROs ($DEVKITPRO/libounce not found)"
fi

if [[ "$DUMPERS_ONLY" == "1" ]]; then
    echo "[build] Dumpers build complete."
    exit 0
fi

# 2. QEMU (aarch64-softmmu with NX2 MMIO bridges)
if [[ "$SKIP_QEMU" == "0" ]]; then
    QEMU_DIR="$REPO_ROOT/third_party/qemu"
    if [[ ! -d "$QEMU_DIR" ]]; then
        echo "[build] Missing $QEMU_DIR — run ./scripts/setup_deps.sh first" >&2
        exit 1
    fi
    if [[ ! -f "$QEMU_DIR/build/build.ninja" ]]; then
        echo "[build] Configuring QEMU..."
        mkdir -p "$QEMU_DIR/build"
        (cd "$QEMU_DIR/build" && "$QEMU_DIR/configure" \
            --target-list=aarch64-softmmu \
            --disable-docs --disable-gtk --disable-sdl \
            --disable-opengl --disable-spice --disable-vnc \
            --disable-werror)
    fi
    echo "[build] Building qemu-system-aarch64..."
    ninja -C "$QEMU_DIR/build" -j"$JOBS" qemu-system-aarch64
fi

# 3. Atmosphère Mesosphere (8-core qemu_virt_a57_debug)
if [[ "$SKIP_MESO" == "0" ]]; then
    if [[ ! -d "$NX2_MESO_DIR" ]]; then
        echo "[build] Missing $NX2_MESO_DIR — run ./scripts/setup_deps.sh first" >&2
        exit 1
    fi
    echo "[build] Building Atmosphère Mesosphere (qemu_virt_a57_debug)..."
    make -C "$NX2_MESO_DIR" qemu_virt_a57_debug -j"$JOBS"
fi

# 4. Vulkan GPU host (with Eglantine MME64 + Ampere->Maxwell->SPIR-V)
if [[ "$SKIP_GPU" == "0" ]]; then
    echo "[build] Building gpu_host/nx2_gpu_host..."
    make -C "$REPO_ROOT/gpu_host" EGLANTINE_DIR="$REPO_ROOT/third_party/Eglantine" -j"$JOBS"
fi

# 5. HLE KIPs & userland NROs
echo "[build] Building HLE KIPs (sm_nx2, pm_nx2) and NROs (nro_test, applet_host)..."
make -C "$REPO_ROOT/hle/sm_nx2" -j"$JOBS"
make -C "$REPO_ROOT/hle/pm_nx2" -j"$JOBS"
if [[ -d "$DEVKITPRO/libounce" ]]; then
    make -C "$REPO_ROOT/hle/nro_test" -j"$JOBS"
    make -C "$REPO_ROOT/hle/applet_host" -j"$JOBS"
else
    echo "[build] WARNING: $DEVKITPRO/libounce not found; skipping nro_test and applet_host"
fi

# 6. Dump-dependent targets (fs_nx2, exefs_pack, sysdata_pack, nx2_loader, mesosphere_virt8.bin)
if [[ -d "$NX2_DUMP_DIR/nx2_exefs_dump" && -d "$NX2_DUMP_DIR/nx2_romfs_dump/sysdata" ]]; then
    echo "[build] Packing Switch 2 dump from $NX2_DUMP_DIR..."
    mkdir -p "$NX2_BOOT_DIR"
    make -C "$REPO_ROOT/hle/fs_nx2" NX2_DUMP_DIR="$NX2_DUMP_DIR" -j"$JOBS"
    python3 "$REPO_ROOT/tools/pack_sysdata.py"
    python3 "$REPO_ROOT/tools/prepare_nso.py"
    make -C "$REPO_ROOT/hle/nx2_loader" -j"$JOBS"
    python3 "$REPO_ROOT/tools/pack_virt8.py" --out "$NX2_BOOT_DIR/mesosphere_virt8.bin"
    echo "[build] Full bootable image ready: $NX2_BOOT_DIR/mesosphere_virt8.bin"
else
    echo "[build] No Switch 2 dump found at $NX2_DUMP_DIR."
    echo "[build] After dumping your console with dumpers/nx2-fw-dumper and dumpers/nx2-romfs-dumper,"
    echo "[build] re-run: NX2_DUMP_DIR=/path/to/dump ./scripts/build_all.sh"
fi
