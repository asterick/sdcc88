#!/usr/bin/env bash
#
# regen-port-patch.sh — regenerate third_party/sdcc/s1c88-port.patch: the port's
# changes to files that exist in upstream SDCC, as a diff of the build tree
# against the pristine tarball. Edit the files under build/sdcc-<ver>/, rebuild,
# test, then run this. Add a newly touched upstream file to s1c88-port.files.
#
#   scripts/regen-port-patch.sh            # rewrite the patch
#   scripts/regen-port-patch.sh --check    # exit 1 if the patch is stale
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
. "${REPO}/scripts/port-tree.sh"

[ -f "$TARBALL" ] || { echo "!! no tarball at $TARBALL — run ./build.sh first" >&2; exit 2; }
FILES="$(grep -v '^#' "$PORT_FILES" | grep .)"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/a" "$tmp/b"
python3 - "$TARBALL" "$tmp/a" $FILES <<'PY'
import sys, tarfile
tar, out, files = sys.argv[1], sys.argv[2], sys.argv[3:]
with tarfile.open(tar) as t:
    members = {m.name.split('/', 1)[1]: m for m in t.getmembers() if '/' in m.name}
    for f in files:
        m = members[f]
        m.name = f
        t.extract(m, out, filter='data')
PY
for f in $FILES; do mkdir -p "$tmp/b/$(dirname "$f")"; cp "${SDCC}/$f" "$tmp/b/$f"; done
( cd "$tmp" && LC_ALL=C diff -urN a b ) \
  | sed -E 's#^(---|\+\+\+) ([ab]/[^[:space:]]+).*#\1 \2#' > "$tmp/new.patch" || true
if [ "${1:-}" = "--check" ]; then
  if cmp -s "$tmp/new.patch" "$PORT_PATCH"; then echo ">> patch is current"; exit 0; fi
  echo "!! patch is stale against the build tree:" >&2
  diff "$PORT_PATCH" "$tmp/new.patch" | head -20 >&2; exit 1
fi
cp "$tmp/new.patch" "$PORT_PATCH"
echo ">> wrote $PORT_PATCH ($(grep -c '^diff ' "$PORT_PATCH") files, $(wc -l < "$PORT_PATCH" | tr -d ' ') lines)"
