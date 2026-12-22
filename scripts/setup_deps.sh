#!/usr/bin/env bash
# Fetch and patch upstream dependencies into third_party/ (QEMU 9.2.0,
# Atmosphère Mesosphere, Eglantine, and optionally libounce).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
THIRD_PARTY="$REPO_ROOT/third_party"

QEMU_REPO_URL="${QEMU_REPO_URL:-https://gitlab.com/qemu-project/qemu.git}"
QEMU_REF="${QEMU_REF:-v9.2.0}"

ATMOSPHERE_REPO_URL="${ATMOSPHERE_REPO_URL:-https://github.com/Atmosphere-NX/Atmosphere.git}"
ATMOSPHERE_REF="${ATMOSPHERE_REF:-3e8915011e1de89f595462d929c1cc3294470896}"

EGLANTINE_REPO_URL="${EGLANTINE_REPO_URL:-https://github.com/Eglantine-Community/Eglantine.git}"
EGLANTINE_REF="${EGLANTINE_REF:-7c288d1f37f712e20318c92846d9c45fdd5a944d}"

LIBOUNCE_REPO_URL="${LIBOUNCE_REPO_URL:-https://github.com/ouncebrew/libounce.git}"
LIBOUNCE_REF="${LIBOUNCE_REF:-20261125}"

WITH_LIBOUNCE=0
CLEAN=0

for arg in "$@"; do
    case "$arg" in
        --with-libounce) WITH_LIBOUNCE=1 ;;
        --clean) CLEAN=1 ;;
        -h|--help)
            echo "Usage: $0 [--with-libounce] [--clean]"
            echo "Env overrides: QEMU_REPO_URL, QEMU_REF, ATMOSPHERE_REPO_URL, ATMOSPHERE_REF,"
            echo "               EGLANTINE_REPO_URL, EGLANTINE_REF, LIBOUNCE_REPO_URL, LIBOUNCE_REF"
            exit 0
            ;;
        *) echo "Unknown argument: $arg" >&2; exit 1 ;;
    esac
done

mkdir -p "$THIRD_PARTY"

clone_at_ref() {
    local name="$1"
    local url="$2"
    local ref="$3"
    local dest="$THIRD_PARTY/$name"

    if [[ "$CLEAN" == "1" && -d "$dest" ]]; then
        rm -rf "$dest"
    fi
    if [[ -d "$dest/.git" ]]; then
        echo "[setup] $name already present at $dest"
        return 0
    fi

    echo "[setup] Fetching $name ($ref) from $url"
    mkdir -p "$dest"
    if [[ "$url" == file://* || -d "$url" ]]; then
        git clone --depth 1 "$url" "$dest"
        if [[ -n "$ref" ]]; then
            git -C "$dest" checkout "$ref" 2>/dev/null || true
        fi
    else
        git -C "$dest" init -q
        git -C "$dest" remote add origin "$url"
        git -C "$dest" fetch --depth 1 origin "$ref"
        git -C "$dest" checkout -q FETCH_HEAD
    fi
}

# 1. QEMU 9.2.0 + NX2 MMIO bridges (GPU/HID + SaveData)
clone_at_ref "qemu" "$QEMU_REPO_URL" "$QEMU_REF"
cp "$REPO_ROOT/qemu/hw_misc/nx2_gpu_bridge.c" "$THIRD_PARTY/qemu/hw/misc/"
cp "$REPO_ROOT/qemu/hw_misc/nx2_save_bridge.c" "$THIRD_PARTY/qemu/hw/misc/"
if git -C "$THIRD_PARTY/qemu" apply --check "$REPO_ROOT/qemu/patches/qemu-9.2.0-nx2.patch" 2>/dev/null; then
    git -C "$THIRD_PARTY/qemu" apply "$REPO_ROOT/qemu/patches/qemu-9.2.0-nx2.patch"
    echo "[setup] Applied qemu-9.2.0-nx2.patch"
else
    echo "[setup] qemu-9.2.0-nx2.patch already applied or skipped"
fi

# 2. Atmosphère (Mesosphere kernel for qemu_virt)
clone_at_ref "Atmosphere" "$ATMOSPHERE_REPO_URL" "$ATMOSPHERE_REF"
if git -C "$THIRD_PARTY/Atmosphere" apply --check "$REPO_ROOT/patches/atmosphere-mesosphere-nx2.patch" 2>/dev/null; then
    git -C "$THIRD_PARTY/Atmosphere" apply "$REPO_ROOT/patches/atmosphere-mesosphere-nx2.patch"
    echo "[setup] Applied atmosphere-mesosphere-nx2.patch"
else
    echo "[setup] atmosphere-mesosphere-nx2.patch already applied or skipped"
fi

# 3. Eglantine (header-only dependencies: MME64 Turing macro + Ampere SASS lowering)
clone_at_ref "Eglantine" "$EGLANTINE_REPO_URL" "$EGLANTINE_REF"

# 4. libounce (optional; needed to build Switch 2 NROs & dumpers if not already in $DEVKITPRO/libounce)
DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
if [[ "$WITH_LIBOUNCE" == "1" || ! -d "$DEVKITPRO/libounce" ]]; then
    clone_at_ref "libounce" "$LIBOUNCE_REPO_URL" "$LIBOUNCE_REF"
fi

echo "[setup] Done. Next step: ./scripts/build_all.sh"
