#!/usr/bin/env bash
#
# regen-port-patch.sh — regenerate third_party/sdcc/s1c88-port.patch: the port's
# changes to files that exist in upstream SDCC, as a diff of the build tree
# against the pristine export. Edit the files under build/sdcc/, rebuild,
# test, then run this. Add a newly touched upstream file to s1c88-port.files.
#
#   scripts/regen-port-patch.sh            # rewrite the patch
#   scripts/regen-port-patch.sh --check    # exit 1 if the patch is stale
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
. "${REPO}/scripts/port-tree.sh"

[ -f "${PRISTINE}/.svn-revision" ] || { echo "!! no pristine export at $PRISTINE — run ./build.sh first" >&2; exit 2; }
FILES="$(grep -v '^#' "$PORT_FILES" | grep .)"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/a" "$tmp/b"
for f in $FILES; do mkdir -p "$tmp/a/$(dirname "$f")"; cp "${PRISTINE}/$f" "$tmp/a/$f"; done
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
