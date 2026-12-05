#!/usr/bin/env bash
#
# vec-reorder-smoke.sh — a banked branch in an absolute area whose target needs
# no bank switch keeps its six bytes, with the branch first and NOPs behind it:
#
#     <branch> disp16 ; nop nop nop
#
# so a dispatch through a vector slot never executes the NOPs.
set -uo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
SDAS="${REPO}/build/sdcc-4.5.0/bin/sdas88"
SDLD="${REPO}/build/sdcc-4.5.0/bin/sdld88"
[ -x "$SDAS" ] || { echo "!! sdas88 not built — run scripts/build-sdas.sh as88" >&2; exit 2; }
[ -x "$SDLD" ] || { echo "!! sdld88 not built — run scripts/build-sdld.sh" >&2; exit 2; }

tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/v.asm" <<'EOF'
	.area _V (ABS)
	.org	0x0200
v:	bjump	tgt
	.area _CODE
tgt:	ret
EOF
"$SDAS" -o "$tmp/v.rel" "$tmp/v.asm" || { echo "FAIL: assemble"; exit 1; }
"$SDLD" -nwxi -b _CODE=0x0100 "$tmp/v.ihx" "$tmp/v.rel" >/dev/null 2>&1 || { echo "FAIL: link"; exit 1; }

# the data record loaded at 0x0200 is the slot
slot="$(gawk '/^:/ { ll = strtonum("0x" substr($0,2,2));
                    if (substr($0,8,2) == "00" && strtonum("0x" substr($0,4,4)) == 0x0200)
                      print toupper(substr($0, 10, ll*2)) }' "$tmp/v.ihx")"

# jrl (F3) at 0x0200 to 0x0100: disp16 = 0x0100 - 0x0202 = 0xFEFE, then three NOPs (FF)
want="F3FEFEFFFFFF"
if [ "$slot" = "$want" ]; then
	echo "== vector-slot reorder GREEN  (slot=$slot) =="
	exit 0
fi
echo "FAIL: slot is $slot, expected $want"
exit 1
