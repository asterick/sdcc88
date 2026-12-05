#!/usr/bin/env bash
#
# build-sdld.sh — build the sdld linker for the S1C88 (bin/sdld88) in the
# configured SDCC tree. sdld is one binary that picks its target from the name
# it is invoked under; sdld88 is the S1C88 one.
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
. "${REPO}/scripts/port-tree.sh"

[ -f "${SDCC}/config.status" ] || { echo "!! tree not configured — run ./build.sh first" >&2; exit 1; }
make -C "${SDCC}/sdas/linksrc" sdcc-ld88
[ -x "${SDCC}/bin/sdld88" ] || { echo "!! ${SDCC}/bin/sdld88 not produced" >&2; exit 1; }
