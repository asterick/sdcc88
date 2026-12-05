#!/usr/bin/env bash
#
# export-upstream-patch.sh — write the whole S1C88 port as one patch against
# upstream SDCC: third_party/sdcc/s1c88-port.patch (changes to existing files)
# followed by the port's own directories as new files. The result is applied to
# a pristine extraction of the tarball to prove it lands without fuzz or rejects.
#
#   scripts/export-upstream-patch.sh [out.patch]     # default build/dist/sdcc-<ver>-s1c88.patch
#
# Apply with:  cd sdcc-<ver> && patch -p1 < out.patch && autoconf
# (configure.ac changes; the generated configure is not part of the patch).
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
. "${REPO}/scripts/port-tree.sh"
OUT="${1:-${REPO}/build/dist/sdcc-${SDCC_VER}-s1c88.patch}"

[ -f "$TARBALL" ] || { echo "!! no tarball at $TARBALL — run ./build.sh first" >&2; exit 2; }
mkdir -p "$(dirname "$OUT")"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT

cp "$PORT_PATCH" "$tmp/out.patch"
mkdir -p "$tmp/a" "$tmp/b"
for d in $PORT_DIRS; do
  mkdir -p "$tmp/b/$d"
  for f in "${REPO}/${d}"/*; do
    [ -f "$f" ] || continue
    case "$f" in *.md) continue ;; esac
    cp "$f" "$tmp/b/$d/"
  done
done
for f in $PORT_NEW_FILES; do
  [ -f "${REPO}/${f}" ] || continue
  mkdir -p "$tmp/b/$(dirname "$f")"; cp "${REPO}/${f}" "$tmp/b/$f"
done
( cd "$tmp" && LC_ALL=C diff -urN a b ) \
  | sed -E 's#^(---|\+\+\+) ([ab]/[^[:space:]]+).*#\1 \2#' >> "$tmp/out.patch" || true

echo ">> verifying against a pristine sdcc-${SDCC_VER}"
python3 - "$TARBALL" "$tmp" <<'PY'
import sys, tarfile
with tarfile.open(sys.argv[1], 'r:bz2') as t:
    try: t.extractall(sys.argv[2], filter='data')
    except TypeError: t.extractall(sys.argv[2])
PY
( cd "$tmp/sdcc-${SDCC_VER}" && patch -p1 --fuzz=0 --no-backup-if-mismatch < "$tmp/out.patch" > "$tmp/patch.log" ) \
  || { echo "!! patch does not apply cleanly:" >&2; tail -20 "$tmp/patch.log" >&2; exit 1; }
if find "$tmp/sdcc-${SDCC_VER}" -name '*.rej' -o -name '*.orig' | grep -q .; then
  echo "!! patch left rejects" >&2; exit 1
fi
# The patched tree must match what the build tree was built from.
for f in $(grep -v '^#' "$PORT_FILES" | grep .); do
  cmp -s "$tmp/sdcc-${SDCC_VER}/$f" "${SDCC}/$f" \
    || { echo "!! $f: build tree differs from the patch — run scripts/regen-port-patch.sh" >&2; exit 1; }
done
cp "$tmp/out.patch" "$OUT"
echo ">> wrote $OUT ($(grep -c '^diff ' "$OUT") files, $(wc -l < "$OUT" | tr -d ' ') lines)"
