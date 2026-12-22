#!/usr/bin/env bash
# Run applet_harness.py across the validated Switch 2 SystemProgram applets.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TIMEOUT_SEC="${1:-105}"

for tid in \
    0400000000001000 \
    0400000000001001 \
    0400000000001003 \
    0400000000001007 \
    0400000000001009 \
    0400000000001013 \
    0400000000001015 \
    0400000000001041 \
    0400000000001048; do
    timeout "$((TIMEOUT_SEC + 90))" python3 "$SCRIPT_DIR/applet_harness.py" "$tid" "$TIMEOUT_SEC" 2>/dev/null | grep VERDICT || true
done
