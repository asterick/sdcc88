#!/usr/bin/env bash
#
# other-ports-check.sh — show that the S1C88 port leaves every other SDCC target
# alone. The same C sources are compiled for each stock port by an unmodified
# SDCC and by the patched one; then assembled and linked by both toolchains.
# Every asm, object and linked image must be identical. (The PIC ports need
# gputils to configure and are not part of the comparison.)
#
#   PRISTINE_BUILD=/path/to/built/pristine/sdcc scripts/other-ports-check.sh
#
# PRISTINE_BUILD is an upstream tree configured like build.sh configures ours, with
# `make -C src`, the sdas/as* backends and `make -C sdas/linksrc all` built.
set -uo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
. "${REPO}/scripts/port-tree.sh"
PRISTINE_BUILD="${PRISTINE_BUILD:-${REPO}/build/sdcc-pristine-build}"
[ -x "${PRISTINE_BUILD}/src/sdcc" ] || { echo "!! no pristine build at ${PRISTINE_BUILD}" >&2; exit 2; }

PORTS="${PORTS:-mcs51 ds390 ds400 z80 z180 r2k r2ka r3ka r4k r5k r6k sm83 tlcs90 ez80 z80n r800 hc08 s08 stm8 pdk13 pdk14 pdk15 mos6502 mos65c02 huc6280 f8 f8l}"
# port : assembler dir : linker (only where both exist in the trees)
TOOLS="mcs51:as8051:sdld z80:asz80:sdldz80 sm83:asgb:sdldgb hc08:as6808:sdld6808 stm8:asstm8:sdldstm8 pdk14:aspdk14:sdldpdk f8:asf8:sdldf8"

for t in $TOOLS; do
  as="$(echo "$t" | cut -d: -f2)"
  [ -x "${SDCC}/bin/sd${as}" ] || { ( cd "${SDCC}" && { [ -f "sdas/${as}/Makefile" ] || ./config.status --file="sdas/${as}/Makefile" >/dev/null 2>&1; } && make -C "sdas/${as}" >/dev/null 2>&1 ); }
done
make -C "${SDCC}/sdas/linksrc" all >/dev/null 2>&1

tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
SRCS="$(ls "${PRISTINE_BUILD}"/device/lib/*.c "${REPO}"/scripts/corpus/*.c)"
strip_ver() { grep -v '^; Version \|^; File Created' "$1"; }
# identical files, or neither tool produced one
same() { if [ -e "$1" ] || [ -e "$2" ]; then cmp -s "$1" "$2"; fi; }

fail=0; total=0
for port in $PORTS; do
  n=0; bad=0; skipped=0
  extra=""; [ "$port" = pic14 ] && extra="-p16f877"; [ "$port" = pic16 ] && extra="-p18f452"
  for src in $SRCS; do
    b="$(basename "$src" .c)"
    # preprocess once (patched driver + pristine headers), compile with both
    if ! PATH="${SDCC}/bin:${PATH}" "${SDCC}/src/sdcc" -m"$port" $extra -I"${PRISTINE_BUILD}/device/include" \
           -I"${PRISTINE_BUILD}/device/include/${port}" -E "$src" > "$tmp/$b.i" 2>/dev/null; then
      skipped=$((skipped+1)); continue
    fi
    "${PRISTINE_BUILD}/src/sdcc" -m"$port" $extra --c1mode -o "$tmp/m.asm" < "$tmp/$b.i" > "$tmp/a.log" 2>&1; ra=$?
    mv "$tmp/m.asm" "$tmp/a.asm" 2>/dev/null
    "${SDCC}/src/sdcc"     -m"$port" $extra --c1mode -o "$tmp/m.asm" < "$tmp/$b.i" > "$tmp/b.log" 2>&1; rb=$?
    mv "$tmp/m.asm" "$tmp/b.asm" 2>/dev/null
    n=$((n+1))
    if [ $ra -ne $rb ] || ! cmp -s "$tmp/a.log" "$tmp/b.log" \
       || { [ $ra -eq 0 ] && ! cmp -s <(strip_ver "$tmp/a.asm") <(strip_ver "$tmp/b.asm"); }; then
      bad=$((bad+1)); echo "   DIFF $port $b"
    elif [ $ra -eq 0 ]; then
      for t in $TOOLS; do
        [ "$(echo "$t" | cut -d: -f1)" = "$port" ] || continue
        as="sd$(echo "$t" | cut -d: -f2)"; ld="$(echo "$t" | cut -d: -f3)"
        cp "$tmp/a.asm" "$tmp/m.asm"
        rm -f "$tmp"/m.rel "$tmp"/p?.rel
        ( cd "$tmp" && "${PRISTINE_BUILD}/bin/$as" -plosgff m.asm >/dev/null 2>&1; mv m.rel pa.rel 2>/dev/null
          "${SDCC}/bin/$as" -plosgff m.asm >/dev/null 2>&1; mv m.rel pb.rel 2>/dev/null )
        if ! same "$tmp/pa.rel" "$tmp/pb.rel"; then bad=$((bad+1)); echo "   DIFF $port $b (assembler)"; continue; fi
        ( cd "$tmp" && cp pa.rel m.rel
          "${PRISTINE_BUILD}/bin/$ld" -n -i -m la m.rel >/dev/null 2>&1
          "${SDCC}/bin/$ld"     -n -i -m lb m.rel >/dev/null 2>&1 )
        [ -e "$tmp/pa.rel" ] || continue
        if ! same "$tmp/la.ihx" "$tmp/lb.ihx" || ! same "$tmp/la.map" "$tmp/lb.map"; then
          bad=$((bad+1)); echo "   DIFF $port $b (linker)"
        fi
        rm -f "$tmp"/la.* "$tmp"/lb.* "$tmp"/p?.rel
      done
    fi
  done
  printf '%-9s %4d sources compared, %d differ, %d not preprocessable\n' "$port" "$n" "$bad" "$skipped"
  total=$((total+n)); fail=$((fail+bad))
done
echo ">> ${total} comparisons, ${fail} differences"
[ "$fail" -eq 0 ]
