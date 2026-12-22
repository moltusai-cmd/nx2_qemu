#!/bin/sh
# Rebuild + redeploy after a campaign, so the next boot skips every title the
# PC already holds.
#
# A freeze (fsp-srv wedged by the patch step on some TIDs) costs a console
# reboot. The console decides what to probe from source/have_sysprog.h, which
# is generated from the PC manifest, so each cycle has to regenerate it,
# rebuild the NRO and push it back over MTP. This script does all three and
# verifies the SHA-256 read back through MTP (an MTP write on this card is not
# guaranteed to survive a reboot, so the read-back is not optional).
#
# Usage: tools/refresh_have.sh [MTP_SD_DIR]
#   default MTP_SD_DIR = /run/user/$UID/gvfs/mtp:host=Nintendo_Nintendo_Switch_2_KAIMTP3000/SD Card

set -e

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(dirname "$HERE")
MTP="${1:-/run/user/$(id -u)/gvfs/mtp:host=Nintendo_Nintendo_Switch_2_KAIMTP3000/SD Card}"
MANIFEST="$ROOT/../nx2_dump_23_0_1/nx2_romfs_dump/sysprog/manifest.txt"

cd "$ROOT"

echo "== 1/4 liste des images deja sur le PC =="
python3 tools/gen_have_list.py "$MANIFEST"

echo "== 2/4 build =="
# The TCP target and the SD freeze are compile-time guarantees: the card must
# never be an output sink again. The inner \" must survive both make and the
# shell, otherwise gcc sees -DNX2RF_TARGET_HOST=192.168.1.50 ("too many
# decimal points in number").
TARGET_HOST="${NX2RF_TARGET_HOST:-192.168.1.50}"
TARGET_PORT="${NX2RF_TARGET_PORT:-7123}"
CFLAGS_X="-DNX2RF_SD_FROZEN -DNX2RF_TARGET_HOST=\\\"${TARGET_HOST}\\\" -DNX2RF_TARGET_PORT=${TARGET_PORT}"
if [ -n "$EXTRA_CFLAGS" ]; then
    CFLAGS_X="$CFLAGS_X $EXTRA_CFLAGS"
    echo "   EXTRA_CFLAGS = $EXTRA_CFLAGS"
fi
make CFLAGS_EXTRA="$CFLAGS_X"

HOST_SHA=$(sha256sum nx2-romfs-dumper.nro | cut -d' ' -f1)
SIZE=$(stat -c %s nx2-romfs-dumper.nro)
echo "host: $SIZE bytes  sha256=$HOST_SHA"

echo "== 3/4 deploiement MTP =="
if [ ! -d "$MTP/switch" ]; then
    echo "ERROR: MTP mount not readable: $MTP" >&2
    echo "       relance kai-mtp sur la console, puis re-essayer" >&2
    exit 1
fi
cp nx2-romfs-dumper.nro "$MTP/switch/nx2-romfs-dumper.nro"
sync
sleep 2

echo "== 4/4 relecture via MTP =="
SD_SHA=$(sha256sum "$MTP/switch/nx2-romfs-dumper.nro" | cut -d' ' -f1)
SD_SIZE=$(stat -c %s "$MTP/switch/nx2-romfs-dumper.nro")
echo "card:  $SD_SIZE bytes  sha256=$SD_SHA"
if [ "$SD_SHA" != "$HOST_SHA" ] || [ "$SD_SIZE" != "$SIZE" ]; then
    echo "ERROR: card copy does not match the host build" >&2
    exit 1
fi
if [ -f "$MTP/nx2_romfs_dump_tcp.txt" ]; then
    echo "cible TCP sur la carte : $(tr '\n' ' ' < "$MTP/nx2_romfs_dump_tcp.txt")"
else
    echo "WARN: sdmc:/nx2_romfs_dump_tcp.txt absent (la cible compilee sera utilisee)" >&2
fi
echo "OK — relancer l'appli sur la console"
