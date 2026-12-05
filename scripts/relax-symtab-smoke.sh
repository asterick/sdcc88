#!/usr/bin/env bash
#
# relax-symtab-smoke.sh — the .map reports the addresses the image really has.
#
# The linker removes the `ld nb` of a banked branch to another module in the
# same bank, and everything behind it moves down three bytes. Symbols behind
# the removed bytes must be listed at their moved address.
set -uo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
SDAS="${REPO}/build/sdcc-4.5.0/bin/sdas88"
SDLD="${REPO}/build/sdcc-4.5.0/bin/sdld88"
[ -x "$SDAS" ] || { echo "!! sdas88 not built — run scripts/build-sdas.sh as88" >&2; exit 2; }
[ -x "$SDLD" ] || { echo "!! sdld88 not built — run scripts/build-sdld.sh" >&2; exit 2; }

tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/a.asm" <<'EOF'
	.globl	far_fn
	.area	_CODE
before::
	nop
	bcall	far_fn
after::
	ret
EOF
cat > "$tmp/b.asm" <<'EOF'
	.area	_CODE
far_fn::
	ret
EOF

"$SDAS" -o "$tmp/a.rel" "$tmp/a.asm" || { echo "FAIL: assemble a"; exit 1; }
"$SDAS" -o "$tmp/b.rel" "$tmp/b.asm" || { echo "FAIL: assemble b"; exit 1; }
"$SDLD" -nmwxi -b _CODE=0x21D0 "$tmp/out.ihx" "$tmp/a.rel" "$tmp/b.rel" >/dev/null 2>&1 \
	|| { echo "FAIL: link"; exit 1; }

map_addr() { gawk -v s="$1" '$2 == s { print toupper($1); exit }' "$tmp/out.map"; }

fail=0
# image: nop ; carl far_fn (3 bytes, `ld nb` removed) ; ret ; ret
grep -qi '^:0621D000FFF20200F8F8' "$tmp/out.ihx" \
	|| { echo "FAIL: image is not nop/carl/ret/ret at 0x21D0: $(head -1 "$tmp/out.ihx")"; fail=1; }
check() {  # symbol expected-address
	local got; got="$(map_addr "$1")"
	[ "$got" = "$2" ] || { echo "FAIL: .map lists $1 at 0x$got, the image has it at 0x$2"; fail=1; }
}
check before 0021D0
check after  0021D4
check far_fn 0021D5

[ "$fail" = 0 ] && echo "relax-symtab ok: before=0x21D0 after=0x21D4 far_fn=0x21D5"
exit "$fail"
