#!/usr/bin/env bash
#
# diff-test.sh — DIFFERENTIAL codegen tests for the s1c88 port.
#
# Each tests/diff/cases/*.c defines diff_run(), which emits "tag:hex\n" lines for
# a battery of computations. The SAME source is compiled two ways and the output
# streams are compared:
#   reference : host cc (native)            -> golden stream
#   candidate : sdcc88 -> sdas88 -> sdld -> romgen -> minimon emulator
# Any divergence is a miscompile (or an unsound test — see tests/diff/harness.h).
#
#   scripts/diff-test.sh              # overlay+rebuild sdcc, then run all cases
#   scripts/diff-test.sh arith       # only cases matching 'arith'
#   EMU_NO_BUILD=1 scripts/diff-test.sh   # skip the compiler rebuild
#   TAP=1 scripts/diff-test.sh       # emit TAP body lines (for scripts/run-tests.sh)
set -uo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
SDCC="${REPO}/build/sdcc"
[ -x "${SDCC}/bin/romgen" ] || "${REPO}/scripts/build-romgen.sh" >/dev/null
SDCCBIN="${SDCC}/src/sdcc"
SDAS="${SDCC}/bin/sdas88"
SDLD="${SDCC}/bin/sdld88"
EMU="${REPO}/tests/emu"
DIFF="${REPO}/tests/diff"
RUNNER="${REPO}/build/emu/runner"
FILTER="${1:-}"
TAP="${TAP:-}"

# In TAP mode, progress/noise goes to stderr so stdout is a clean TAP stream.
note() { if [ -n "$TAP" ]; then echo "$@" >&2; else echo "$@"; fi; }
report_pass() {  # $1=name $2=extra-text(pretty only)
  if [ -n "$TAP" ]; then echo "ok - diff/$1"; else echo "PASS${2:+ $2}"; fi
  pass=$((pass+1))
}
report_fail() {  # $1=name $2=verdict $3=diagfile
  if [ -n "$TAP" ]; then
    echo "not ok - diff/$1 # $2"
    [ -n "${3:-}" ] && [ -s "$3" ] && sed 's/^/#   /' "$3"
  else
    echo "$2"
    [ -n "${3:-}" ] && [ -s "$3" ] && sed 's/^/    /' "$3"
  fi
  fail=$((fail+1))
}

[ -x "$SDAS" ] && [ -x "$SDLD" ] || { echo "!! build sdas88 + sdld88 first" >&2; exit 2; }

# --- overlay + rebuild the compiler (same as dev.sh / emu-test.sh) ---
if [ -z "${EMU_NO_BUILD:-}" ]; then
  [ -f "${SDCC}/config.status" ] || { echo ">> not configured — run ./build.sh first" >&2; exit 2; }
  note ">> overlay + build sdcc"
  ( . "${REPO}/scripts/port-tree.sh"; overlay_port )
  if ! make -C "${SDCC}/src" > /tmp/sdcc88-build.log 2>&1; then
    echo "!! BUILD FAILED:" >&2; grep -iE "error:|Error [0-9]+" /tmp/sdcc88-build.log | head -20 >&2; exit 1
  fi
fi
[ -x "$SDCCBIN" ] || { echo "!! no sdcc at ${SDCCBIN}" >&2; exit 2; }

note ">> build emulator runner"
make -s -C "$EMU" >&2 || { echo "!! runner build FAILED" >&2; exit 1; }

OUT="$(mktemp -d)"; trap 'rm -rf "$OUT"' EXIT

# --- crt0 and the runtime library, as installed by build-runtime.sh ---
LIBDIR="${SDCC}/share/sdcc/lib/s1c88"
[ -f "${LIBDIR}/s1c88.lib" ] || "${REPO}/scripts/build-runtime.sh" >&2 || { echo "!! runtime build FAILED" >&2; exit 1; }
"$SDAS" -o "${OUT}/crt0.rel" "${REPO}/device/lib/s1c88/crt0.s" || { echo "!! crt0 assemble FAILED"; exit 1; }

pass=0; fail=0
for src in "${DIFF}"/cases/*.c; do
  b="$(basename "$src" .c)"
  case "$b" in *"$FILTER"*) ;; *) continue ;; esac
  [ -z "$TAP" ] && printf "  %-14s " "$b"

  # one TU = the case + a main() that calls diff_run(). The path is written INTO
  # the file, where MSYS2's command-line path conversion can't reach it — the
  # native mingw gcc can't open /d/... paths, so hand it a Windows-style one.
  inc="$src"
  command -v cygpath >/dev/null 2>&1 && inc="$(cygpath -m "$src")"
  printf '#include "%s"\nint main(void){diff_run();return 0;}\n' "$inc" > "${OUT}/wrap.c"

  # --- reference: host build + run -> golden ---
  if ! cc -O2 -w -DDIFF_HOST -I "$DIFF" "${OUT}/wrap.c" -o "${OUT}/host" 2>"${OUT}/err"; then
    head -10 "${OUT}/err" > "${OUT}/diag"; report_fail "$b" "HOST-COMPILE-FAIL" "${OUT}/diag"; continue
  fi
  "${OUT}/host" > "${OUT}/golden" 2>/dev/null

  # --- candidate: sdcc88 -> sdas88 -> link -> romgen -> emulator ---
  if ! cc -std=gnu17 -E -P -I "$DIFF" "${OUT}/wrap.c" > "${OUT}/${b}.i" 2>"${OUT}/err"; then
    report_fail "$b" "CPP-FAIL" "${OUT}/err"; continue
  fi
  if ! "$SDCCBIN" -ms1c88 ${SDCC_OPTS:-} --c1mode -o "${OUT}/${b}.asm" < "${OUT}/${b}.i" 2>"${OUT}/err" \
     || grep -qiE 'Internal Error|backtrace|FATAL' "${OUT}/err"; then
    head -10 "${OUT}/err" > "${OUT}/diag"; report_fail "$b" "COMPILE-FAIL" "${OUT}/diag"; continue
  fi
  if ! "$SDAS" -o "${OUT}/${b}.rel" "${OUT}/${b}.asm" > "${OUT}/err" 2>&1; then
    head -10 "${OUT}/err" > "${OUT}/diag"; report_fail "$b" "ASSEMBLE-FAIL" "${OUT}/diag"; continue
  fi
  # __far data lane (task #9, mirrors emu-test.sh): a case using __far gets a
  # _FAR area at its PHYSICAL address (page 1 = 0x10000), and romgen treats that
  # range as physical so the codegen's (sym>>16) page byte matches the data bus.
  FAR_LINK=""; FAR_ROMGEN=""
  if grep -q '__far' "$src"; then
    FAR_LINK="-a _FAR=0x10000"; FAR_ROMGEN="--far=0x10000-0x1ffff"
  fi
  if ! "$SDLD" -nwxi -a _CODE=0x21D0 -a _DATA=0x1000 ${FAR_LINK} \
        "${OUT}/${b}.ihx" "${OUT}/crt0.rel" "${OUT}/${b}.rel" -k "$LIBDIR" -l s1c88 > "${OUT}/err" 2>&1 \
     || grep -qE "Undefined Global|relocation error|Range Exceeded|Overflow" "${OUT}/err"; then
    grep -E "Undefined Global|ASlink" "${OUT}/err" | sort -u > "${OUT}/diag"
    report_fail "$b" "LINK-FAIL" "${OUT}/diag"; continue
  fi
  if ! "${SDCC}/bin/romgen" "${OUT}/${b}.ihx" "${OUT}/${b}.min" ${FAR_ROMGEN} > "${OUT}/err" 2>&1; then
    report_fail "$b" "ROMGEN-FAIL" "${OUT}/err"; continue
  fi
  "$RUNNER" "${OUT}/${b}.min" > "${OUT}/guest" 2>"${OUT}/rerr"; rc=$?

  # --- compare ---
  if [ "$rc" -ne 0 ]; then
    head -5 "${OUT}/rerr" > "${OUT}/diag"; report_fail "$b" "RUN-FAIL (rc=$rc)" "${OUT}/diag"; continue
  fi
  if cmp -s "${OUT}/golden" "${OUT}/guest"; then
    n="$(wc -l < "${OUT}/golden")"
    report_pass "$b" "($n values match)"
  else
    d="$(diff "${OUT}/golden" "${OUT}/guest" | grep -cE '^[<>]')"
    diff "${OUT}/golden" "${OUT}/guest" | grep -E '^[<>]' | head -20 > "${OUT}/diag"
    report_fail "$b" "DIFF ($d lines: < host  > guest)" "${OUT}/diag"
  fi
done

# DIFF_SAVE_DIR=<dir>: keep the per-case guest pipeline products (.i .asm .rel
# .ihx .min) for offline comparison — e.g. byte-diffing a CI host's codegen
# against another host's. The work dir itself is a mktemp cleaned on exit.
if [ -n "${DIFF_SAVE_DIR:-}" ]; then
  mkdir -p "$DIFF_SAVE_DIR"
  cp -f "${OUT}"/*.i "${OUT}"/*.asm "${OUT}"/*.rel "${OUT}"/*.ihx "${OUT}"/*.min \
        "$DIFF_SAVE_DIR"/ 2>/dev/null || true
fi

if [ -z "$TAP" ]; then echo "== diff-test: ${pass} passed, ${fail} failed =="; fi
[ "$fail" -eq 0 ]
