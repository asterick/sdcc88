# Shared by the build scripts: where the port lives in the SDCC tree.
#
# PORT_DIRS are the directories the port adds to SDCC and PORT_NEW_FILES the
# single files; this repository mirrors both at the same paths. Everything the port changes in files SDCC already has
# is third_party/sdcc/s1c88-port.patch (file list: s1c88-port.files).
SDCC_VER=4.5.0
SDCC="${SDCC:-${REPO}/build/sdcc-${SDCC_VER}}"
TARBALL="${REPO}/build/sdcc-src-${SDCC_VER}.tar.bz2"
PORT_PATCH="${REPO}/third_party/sdcc/s1c88-port.patch"
PORT_FILES="${REPO}/third_party/sdcc/s1c88-port.files"
PORT_DIRS="src/s1c88 sdas/as88 device/lib/s1c88 device/include/s1c88 device/include/asm/s1c88"
# Single files the port adds inside directories SDCC already has (same mirroring).
PORT_NEW_FILES="sdas/linksrc/lks1c88.c sdas/linksrc/lks1c88.h"

# Copy the port's own directories into the SDCC tree (only files that changed,
# so make rebuilds no more than it must).
overlay_port() {
  local d f
  for d in $PORT_DIRS; do
    mkdir -p "${SDCC}/${d}"
    for f in "${REPO}/${d}"/*; do
      [ -f "$f" ] || continue
      case "$f" in *.md) continue ;; esac
      cmp -s "$f" "${SDCC}/${d}/$(basename "$f")" || cp "$f" "${SDCC}/${d}/"
    done
  done
  for f in $PORT_NEW_FILES; do
    [ -f "${REPO}/${f}" ] || continue
    cmp -s "${REPO}/${f}" "${SDCC}/${f}" || cp "${REPO}/${f}" "${SDCC}/${f}"
  done
}
