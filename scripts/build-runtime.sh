#!/usr/bin/env bash
#
# build-runtime.sh — build the s1c88 runtime (crt0.rel + s1c88.lib) with SDCC's
# own device/lib Makefiles and stage it, with the device headers, under
# share/sdcc/ where the in-tree driver looks for them.
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
. "${REPO}/scripts/port-tree.sh"
LIBDIR="${SDCC}/share/sdcc/lib/s1c88"
INCDIR="${SDCC}/share/sdcc/include"

[ -x "${SDCC}/src/sdcc" ]    || { echo "!! sdcc not built — run ./build.sh" >&2; exit 2; }
[ -x "${SDCC}/bin/sdas88" ]  || { echo "!! sdas88 not built — run scripts/build-sdas.sh" >&2; exit 2; }
overlay_port

# The tree is configured without the stock ports' libraries; generate just the
# two Makefiles the s1c88 library needs.
( cd "${SDCC}" && for m in device/lib/Makefile device/lib/s1c88/Makefile; do
    [ -f "$m" ] || ./config.status --file="$m"
  done )

echo ">> installing headers -> ${INCDIR}/"
mkdir -p "${INCDIR}/s1c88" "${LIBDIR}"
cp "${SDCC}/device/include/"*.h "${INCDIR}/"
cp -r "${SDCC}/device/include/asm" "${INCDIR}/"
cp "${SDCC}/device/include/s1c88/"*.h "${INCDIR}/s1c88/"

# The library objects depend only on their sources, so rebuild them all when
# the compiler or assembler is newer than the last library build.
STAMP="${SDCC}/device/lib/s1c88/.built"
if [ ! -f "$STAMP" ] || [ "${SDCC}/src/sdcc" -nt "$STAMP" ] || [ "${SDCC}/bin/sdas88" -nt "$STAMP" ]; then
  make -C "${SDCC}/device/lib/s1c88" clean > /dev/null 2>&1 || true
  rm -rf "${SDCC}/device/lib/build/s1c88"
fi

echo ">> building the s1c88 library"
make -C "${SDCC}/device/lib" model-s1c88 > "${SDCC}/device/lib/s1c88-build.log" 2>&1 \
  || { echo "!! library build FAILED:" >&2; grep -B2 -E 'rror|\*\*\*' "${SDCC}/device/lib/s1c88-build.log" | head -20 >&2; exit 1; }
touch "$STAMP"
rm -f "${LIBDIR}"/*
cp "${SDCC}/device/lib/build/s1c88/"* "${LIBDIR}/"
echo ">> installed: ${LIBDIR}/{crt0.rel, s1c88.lib + $(grep -c . "${LIBDIR}/s1c88.lib") modules}"
