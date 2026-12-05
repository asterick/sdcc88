# Shared by the build scripts: where the port lives in the SDCC tree.
#
# PORT_DIRS are the directories the port adds to SDCC and PORT_NEW_FILES the
# single files; this repository mirrors both at the same paths. Everything the port changes in files SDCC already has
# is third_party/sdcc/s1c88-port.patch (file list: s1c88-port.files).
SDCC_REV=17348                  # Subversion revision of trunk/sdcc the port is based on
SDCC_SHA256=fc826157f5dc68a6af16c5f3c6d19a46330e6aeddffc5ca3284dae7f34d8f18d
SDCC="${SDCC:-${REPO}/build/sdcc}"
PRISTINE="${REPO}/build/sdcc-r${SDCC_REV}-pristine"   # unmodified export of that revision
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

# Export the pinned SDCC revision into $PRISTINE (once) and check its contents.
fetch_sdcc() {
  if [ ! -f "${PRISTINE}/.svn-revision" ]; then
    echo ">> exporting SDCC trunk r${SDCC_REV}"
    rm -rf "${PRISTINE}"
    python3 "${REPO}/scripts/fetch-sdcc.py" "${SDCC_REV}" "${PRISTINE}" > /dev/null
  fi
  [ "$(cat "${PRISTINE}/.svn-revision")" = "${SDCC_REV} ${SDCC_SHA256}" ] \
    || { echo "ERROR: ${PRISTINE} is not SDCC r${SDCC_REV} (content digest mismatch)" >&2; return 1; }
}
