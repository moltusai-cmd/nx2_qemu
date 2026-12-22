#!/usr/bin/env bash
# Launch the Switch 2 HLE emulation chain: gpu_host (Vulkan host GPU) + QEMU TCG
# (Mesosphere qemu_virt with the sm_nx2/fs_nx2/pm_nx2/nx2_loader KIPs).
#
# Usage: tools/run_virt8.sh [timeout_sec] [serial_log] [qemu_log]
# Env overrides:
#   NX2_DUMP_DIR   path to your Switch 2 dump (default: <repo>/dump)
#   NX2_BOOT_DIR   directory for packed images & logs (default: <repo>/boot_cache)
#   NX2_QEMU_BIN   path to qemu-system-aarch64
#   NX2_GPU_BIN    path to nx2_gpu_host
#   NX2_GPU_HOST=0 do not autostart nx2_gpu_host
#   NX2_GPU_HEADLESS=1 run without X11 window
#   NX2_GPU_SOCKET UNIX socket path for GPU bridge
#   NX2_GPU_CACHE_DIR disk cache directory for SPIR-V & Vulkan pipeline cache
#   NX2_SAVE_DIR   host SaveData directory ("" disables persistence)
#   NX2_QEMU_ACCEL, NX2_QEMU_SMP, NX2_QEMU_MEM
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

export NX2_DUMP_DIR="${NX2_DUMP_DIR:-$REPO_ROOT/dump}"
BOOT_DIR="${NX2_BOOT_DIR:-$REPO_ROOT/boot_cache}"
export NX2_BOOT_DIR

QEMU="${NX2_QEMU_BIN:-$REPO_ROOT/third_party/qemu/build/qemu-system-aarch64}"
GPU_HOST="${NX2_GPU_BIN:-$REPO_ROOT/gpu_host/nx2_gpu_host}"

TIMEOUT_SEC="${1:-120}"
SER_LOG="${2:-$BOOT_DIR/ser_nx2_virt.log}"
QEMU_LOG="${3:-$BOOT_DIR/qemu_nx2_virt.log}"
MESO_BIN="${NX2_MESO_BIN:-$BOOT_DIR/mesosphere_virt8.bin}"

ACCEL="${NX2_QEMU_ACCEL:-tcg,thread=single,tb-size=128}"
SMP="${NX2_QEMU_SMP:-8}"
MEM="${NX2_QEMU_MEM:-5376M}"   # exefs_pack window 0x160000000+640M must stay inside guest RAM
GPU_SOCKET="${NX2_GPU_SOCKET:-$BOOT_DIR/nx2_gpu.sock}"
FRAME_PPM="${NX2_GPU_FRAME:-$BOOT_DIR/nx2_frame_live.ppm}"
GPU_CACHE_DIR="${NX2_GPU_CACHE_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/nx2_gpu_host/spirv}"
NX2_SAVE_DIR="${NX2_SAVE_DIR-$REPO_ROOT/savedata}"
if [[ -n "$NX2_SAVE_DIR" ]]; then
    mkdir -p "$NX2_SAVE_DIR"
fi
export NX2_SAVE_DIR
export NX2_GPU_SOCK="$GPU_SOCKET"

mkdir -p "$BOOT_DIR"

if [[ ! -f "$BOOT_DIR/sysdata_pack.bin" ]]; then
    python3 "$REPO_ROOT/tools/pack_sysdata.py"
fi
if [[ ! -f "$BOOT_DIR/exefs_pack.bin" ]]; then
    python3 "$REPO_ROOT/tools/prepare_nso.py"
fi
if [[ ! -f "$MESO_BIN" ]]; then
    python3 "$REPO_ROOT/tools/pack_virt8.py" --out "$MESO_BIN"
fi

# --- GPU host: reuse one that is already listening, otherwise start our own ---------
GPU_HOST_PID=""
gpu_host_listening() { [[ -S "$GPU_SOCKET" ]] && pgrep -f "$GPU_HOST" >/dev/null; }

if gpu_host_listening; then
    echo "[run_virt8] reusing nx2_gpu_host on $GPU_SOCKET"
elif [[ "${NX2_GPU_HOST:-1}" == "1" ]]; then
    rm -f "$GPU_SOCKET"
    GPU_ARGS=(--sock "$GPU_SOCKET" --dump-ppm "$FRAME_PPM"
              --spirv-cache "$GPU_CACHE_DIR")
    [[ "${NX2_GPU_HEADLESS:-0}" == "1" ]] || GPU_ARGS+=(--window)
    setsid "$GPU_HOST" "${GPU_ARGS[@]}" > "$BOOT_DIR/gpu_host_live.log" 2>&1 &
    GPU_HOST_PID=$!
    for _ in $(seq 1 50); do
        [[ -S "$GPU_SOCKET" ]] && break
        sleep 0.1
    done
    [[ -S "$GPU_SOCKET" ]] || { echo "[run_virt8] nx2_gpu_host did not create $GPU_SOCKET" >&2; exit 1; }
    echo "[run_virt8] nx2_gpu_host pid=$GPU_HOST_PID socket=$GPU_SOCKET"
fi

cleanup() {
    if [[ -n "$GPU_HOST_PID" ]]; then
        kill -- "-$GPU_HOST_PID" 2>/dev/null || kill "$GPU_HOST_PID" 2>/dev/null || true
    fi
}
trap cleanup EXIT INT TERM

timeout "$TIMEOUT_SEC" "$QEMU" \
    -machine virt,gic-version=2,virtualization=on \
    -cpu max,pauth-impdef=on -accel "$ACCEL" \
    -smp "$SMP" -m "$MEM" -display none \
    -kernel "$MESO_BIN" \
    -device loader,file="$BOOT_DIR/sysdata_pack.bin",addr=0x140000000,force-raw=on \
    -device loader,file="$BOOT_DIR/exefs_pack.bin",addr=0x160000000,force-raw=on \
    -serial "file:$SER_LOG" >"$QEMU_LOG" 2>&1 || true

cat "$SER_LOG"
