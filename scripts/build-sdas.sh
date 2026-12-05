#!/usr/bin/env bash
#
# build-sdas.sh — build an sdas assembler in the configured SDCC tree.
#
#   scripts/build-sdas.sh            # as88 -> bin/sdas88 (the S1C88 assembler)
#   scripts/build-sdas.sh asz80      # any stock backend, e.g. bin/sdasz80
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
. "${REPO}/scripts/port-tree.sh"
BACKEND="${1:-as88}"

[ -f "${SDCC}/config.status" ] || { echo "!! tree not configured — run ./build.sh first" >&2; exit 1; }
overlay_port
[ -f "${SDCC}/sdas/${BACKEND}/Makefile" ] \
  || ( cd "${SDCC}" && ./config.status --file="sdas/${BACKEND}/Makefile" )
make -C "${SDCC}/sdas/${BACKEND}"
