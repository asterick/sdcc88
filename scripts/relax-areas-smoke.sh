#!/usr/bin/env bash
#
# relax-areas-smoke.sh — what the linker may move when it relaxes a banked
# branch, and when it may reorder a vector slot.
#
# Removing the `ld nb` of a banked branch moves the code laid out behind it:
# the rest of its area and the relocatable areas placed directly after it.
# An area based with `-b AREA=addr`, an area behind a gap in the layout and
# another bank stay where they are.
#
# A banked branch in an absolute area is reordered (branch first, NOPs behind)
# only when its six bytes arrive in one T record of the object file; otherwise
# the `ld nb` in front of the branch is replaced by NOPs in place.
set -uo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
SDAS="${REPO}/build/sdcc-4.5.0/bin/sdas88"
SDLD="${REPO}/build/sdcc-4.5.0/bin/sdld88"
[ -x "$SDAS" ] || { echo "!! sdas88 not built — run scripts/build-sdas.sh as88" >&2; exit 2; }
[ -x "$SDLD" ] || { echo "!! sdld88 not built — run scripts/build-sdld.sh" >&2; exit 2; }

tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
fail=0
ok()   { printf "  ok    %s\n" "$1"; }
bad()  { printf "  FAIL  %s\n" "$1"; fail=1; }

# symbol address from a .map ("  018800  _ftbl  fb1" style rows)
symaddr() { gawk -v s="$2" '$2 == s { print toupper($1); exit }' "$1"; }
# area base from a .map ("_FAR   018800  000004 = ..." rows)
areabase() { gawk -v a="$2" '$1 == a { print toupper($2); exit }' "$1"; }

# ---------------------------------------------------------------------------
# 1. Two modules in bank 1 with two droppable same-bank bcalls, then a __far
#    table in an explicitly based area higher in the same bank, and a second
#    relocatable area placed sequentially (no -b) right behind the code.
#      - _FAR (based) must stay at 0x18800
#      - _TAIL (sequential) must move down by the 6 removed bytes
#      - the code's `ld hl,#_ftbl` must load 0x8800
# ---------------------------------------------------------------------------
cat > "$tmp/m1.asm" <<'EOF'
	.module m1
	.globl b1_other
	.globl _ftbl
	.globl tail_sym
	.area _CODE_1
b1_fn::
	bcall b1_other		; cross-module, same bank -> dropped
	bcall b1_other		; cross-module, same bank -> dropped
	ld hl,#_ftbl
	ld a,#((_ftbl) >> 16)
	ret
	.area _TAIL
tail_sym::
	.db 0x11
	.area _FAR
_ftbl::
	.db 0xA5, 0x5A, 0x11, 0x22
EOF
cat > "$tmp/m2.asm" <<'EOF'
	.module m2
	.area _CODE_1
b1_other::
	ld a,#0x77
	ret
EOF
"$SDAS" -o "$tmp/m1.rel" "$tmp/m1.asm" && "$SDAS" -o "$tmp/m2.rel" "$tmp/m2.asm" || { echo "FAIL: assemble"; exit 1; }
"$SDLD" -nwxi -m -b _CODE=0x21D0 -b _CODE_1=0x18000 -b _FAR=0x18800 "$tmp/r.ihx" "$tmp/m1.rel" "$tmp/m2.rel" >/dev/null 2>&1 \
	|| { echo "FAIL: link"; exit 1; }

far="$(symaddr "$tmp/r.map" _ftbl)"
[ "$far" = "018800" ] && ok "based _FAR symbol stays at 0x18800" \
	|| bad "based _FAR symbol moved to $far"
# _CODE_1 is 21 bytes as assembled; both `ld nb` are removed, so _TAIL follows at 0x1800F
tail="$(symaddr "$tmp/r.map" tail_sym)"
[ "$tail" = "01800F" ] && ok "sequential _TAIL follows the relaxed code at 0x1800F" \
	|| bad "sequential _TAIL is at $tail, expected 01800F"
grep -qi '^:01800F0011' "$tmp/r.ihx" && ok "_TAIL byte emitted at 0x800F (bank 1)" \
	|| bad "_TAIL byte not at 0x800F: $(grep -i '^:01' "$tmp/r.ihx")"
# the far table's bytes must be AT the pinned address in the image
if grep -qi '^:04880000A55A1122' "$tmp/r.ihx"; then
	ok "far table bytes emitted at 0x8800 (bank 1)"
else
	bad "far table bytes not at 0x8800: $(grep -i 'A55A1122' "$tmp/r.ihx")"
fi
# the code's `ld hl,#_ftbl` (C5 ll hh) must load 0x8800
code_rec="$(grep -i '^:..8000' "$tmp/r.ihx" | head -1 | tr 'a-f' 'A-F')"
case "$code_rec" in
	*C50088*) ok "ld hl,#_ftbl relocates to 0x8800 (not shifted by the drops)" ;;
	*)        bad "ld hl,#_ftbl mis-relocated in: $code_rec" ;;
esac

# ---------------------------------------------------------------------------
# 2. An explicitly based second code area in bank 0 must not move.
# ---------------------------------------------------------------------------
cat > "$tmp/c2a.asm" <<'EOF'
	.area _CODE
	.globl o
f::
	bcall o
	bcall o
	ret
	.area _CODE2
g::
	ret
EOF
printf '\t.area _CODE\no::\n\tret\n' > "$tmp/c2b.asm"
"$SDAS" -o "$tmp/c2a.rel" "$tmp/c2a.asm" && "$SDAS" -o "$tmp/c2b.rel" "$tmp/c2b.asm" || { echo "FAIL: assemble"; exit 1; }
"$SDLD" -nwxi -m -b _CODE=0x21D0 -b _CODE2=0x2300 "$tmp/c2.ihx" "$tmp/c2a.rel" "$tmp/c2b.rel" >/dev/null 2>&1 || { echo "FAIL: link"; exit 1; }
g_addr="$(symaddr "$tmp/c2.map" g)"
[ "$g_addr" = "002300" ] && ok "explicit -b _CODE2=0x2300 honoured" \
	|| bad "explicit -b _CODE2 base moved to $g_addr"

# ---------------------------------------------------------------------------
# 3. Vector slots at every offset around the T-record boundary. Each slot must
#    branch to t1 in one of the two shapes, and both shapes must occur.
# ---------------------------------------------------------------------------
reordered=0; inplace=0
for n in 5 6 7 8 9 10 11 12 13; do
	printf '\t.globl t1\n\t.area _VEC (ABS)\n\t.org 0x2102\n\t.rept %d\n\tnop\n\t.endm\n\tbjump t1\n\tnop\n\tnop\n\t.area _CODE\nt1:: ret\n' "$n" > "$tmp/v$n.asm"
	"$SDAS" -o "$tmp/v$n.rel" "$tmp/v$n.asm" || { bad "assemble v$n"; continue; }
	"$SDLD" -nwxi -b _CODE=0x2200 "$tmp/v$n.ihx" "$tmp/v$n.rel" >/dev/null 2>&1 || { bad "link v$n"; continue; }
	# the image bytes from 0x2102 on, across however many records carry them
	bytes="$(gawk '/^:/ { ll=strtonum("0x" substr($0,2,2)); a=strtonum("0x" substr($0,4,4));
	                     if (substr($0,8,2)=="00" && a>=0x2102 && a<0x2200) printf "%s", toupper(substr($0,10,ll*2)) }' "$tmp/v$n.ihx")"
	slot="${bytes:$((n*2)):12}"
	if [ "${slot:0:2}" = "F3" ] && [ "${slot:6:6}" = "FFFFFF" ]; then    # jrl disp16 ; nop nop nop
		lo="${slot:2:2}"; hi="${slot:4:2}"; op=$((0x2102 + n)); reordered=$((reordered+1))
	elif [ "${slot:0:6}" = "FFFFFF" ] && [ "${slot:6:2}" = "F3" ]; then  # nop nop nop ; jrl disp16
		lo="${slot:8:2}"; hi="${slot:10:2}"; op=$((0x2102 + n + 3)); inplace=$((inplace+1))
	else
		bad "slot v$n unrecognised: $slot (image: $bytes)"; continue
	fi
	disp=$((0x$hi * 256 + 0x$lo)); [ $disp -ge 32768 ] && disp=$((disp - 65536))
	tgt=$((op + 2 + disp))                     # jrl: target = address of disp16 + 1 + disp16
	[ $tgt -eq $((0x2200)) ] || bad "slot v$n branch resolves to $(printf 0x%04X $tgt), expected 0x2200 ($slot)"
done
[ "$reordered" -gt 0 ] && [ "$inplace" -gt 0 ] \
	&& ok "vector slots: $reordered reordered, $inplace with NOPs in place, all branch to t1" \
	|| bad "vector slots: reordered=$reordered in-place=$inplace — expected both kinds across the record boundary"

[ "$fail" -eq 0 ] && echo "== relax-areas smoke GREEN ==" || echo "== relax-areas smoke FAILED =="
exit "$fail"
