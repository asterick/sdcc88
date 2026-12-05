#!/usr/bin/env bash
#
# build.sh — build the S1C88 (Pokemon Mini) SDK: upstream SDCC trunk plus the s1c88 port.
#
# The port is kept as a contribution to the SDCC tree (see scripts/port-tree.sh). This
# script exports the pinned SDCC revision, adds the port, and builds with SDCC's own
# configure and makefiles: the sdcc driver, sdcpp, sdas88, sdld88, romgen and the
# runtime (crt0 + s1c88.lib + headers). The result under build/sdcc/ is a usable SDK:
#   sdcc -ms1c88 game.c -o game.ihx && romgen game.ihx game.min
#
# Requirements (Debian/Ubuntu/WSL):
#   sudo apt-get install -y build-essential flex bison m4 autoconf gawk libboost-dev zlib1g-dev python3
#
# Usage:
#   ./build.sh           # incremental
#   ./build.sh --fresh   # discard build/sdcc and rebuild (needed when the port patch changes)
#
set -euo pipefail

REPO="$(cd "$(dirname "$0")" && pwd)"
. "${REPO}/scripts/port-tree.sh"
BUILD="${REPO}/build"

# Windows host (MSYS2/MinGW)? A few configure knobs + the sdcpp wrapper handling differ
# (see the MSYS2 mingw-w64-sdcc PKGBUILD, which this follows).
HOST_WINDOWS=
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) HOST_WINDOWS=1 ;; esac

[ "${1:-}" = "--fresh" ] && { echo ">> --fresh: removing ${SDCC}"; rm -rf "${SDCC}"; }
mkdir -p "${BUILD}"

# 1. Export the pinned SDCC trunk revision (cached, content-checked) and start
#    the build tree as a copy of it.
fetch_sdcc
if [ ! -d "${SDCC}" ]; then
  echo ">> creating ${SDCC}"
  cp -a "${PRISTINE}" "${SDCC}"
fi

# 3. Add the port: its own directories, then its changes to existing SDCC files.
#    patch(1), not `git apply`: build/ sits inside this repository, where `git apply`
#    resolves paths against the outer repo and silently does nothing.
echo ">> adding the s1c88 port to the SDCC tree"
overlay_port
if ! grep -q 'TARGET_ID_S1C88' "${SDCC}/src/port.h"; then
  echo ">> applying s1c88-port.patch"
  ( cd "${SDCC}" && patch -p1 --forward < "${PORT_PATCH}" )
  # configure.ac changed: regenerate configure (and force a reconfigure below).
  ( cd "${SDCC}" && autoconf && rm -f config.status )
  cksum < "${PORT_PATCH}" > "${SDCC}/.s1c88-port.cksum"
fi
grep -q 'TARGET_ID_S1C88' "${SDCC}/src/port.h" \
  || { echo "ERROR: s1c88-port.patch did not apply" >&2; exit 1; }
[ "$(cksum < "${PORT_PATCH}")" = "$(cat "${SDCC}/.s1c88-port.cksum" 2>/dev/null)" ] \
  || { echo "ERROR: s1c88-port.patch changed since this tree was patched — rerun with --fresh" >&2; exit 1; }

# 4. Windows-on-ARM host support for the bundled preprocessor (inert elsewhere).
if ! grep -qF 'aarch64-*-mingw*' "${SDCC}/support/cpp/gcc/config.host"; then
  echo ">> applying winport_aarch64_host.patch"
  ( cd "${SDCC}" && patch -p1 --forward < "${REPO}/third_party/sdcc/winport_aarch64_host.patch" )
fi

# 5. Configure with the stock ports enabled next to s1c88 (the PIC ports need gputils
#    at configure time and are left out). Only the s1c88 device library is built
#    (below), so the other ports' libraries are left unconfigured; LIB_TYPE=LIB selects
#    the plain-text library index, which needs no sdar.
#    -std=gnu17: parts of SDCC do not compile as C23, the default of recent compilers.
cd "${SDCC}"
if [ ! -f config.status ]; then
  echo ">> configure"
  if [ -n "$HOST_WINDOWS" ]; then
    # MSYS2/MinGW (per the mingw-w64-sdcc PKGBUILD): the config header wants the native dir
    # separator; werror trips on mingw-only warnings. -static so the shipped
    # binaries don't depend on the MinGW runtime DLLs (libstdc++/libgcc/winpthread).
    # The ada probe hangs-then-fails under clang (the CLANGARM64 environment) —
    # answer it up front (harmless under gcc).
    ./configure \
      --disable-pic14-port --disable-pic16-port \
      --disable-device-lib --disable-ucsim --disable-sdcdb --disable-sdbinutils \
      --disable-non-free --disable-packihx \
      --disable-werror sdccconf_h_dir_separator='\\' \
      acx_cv_cc_gcc_supports_ada=no \
      CFLAGS='-g -O2 -std=gnu17' LDFLAGS='-static' LIB_TYPE=LIB
  else
    ./configure \
      --disable-pic14-port --disable-pic16-port \
      --disable-device-lib --disable-ucsim --disable-sdcdb --disable-sdbinutils \
      --disable-non-free --disable-packihx \
      CFLAGS='-g -O2 -std=gnu17' LIB_TYPE=LIB
  fi
fi

# 7. Build the sdcc compiler driver (with the s1c88 port). This builds src/ only — the codegen.
echo ">> make (sdcc compiler driver)"
make -C src

# 8. Build the rest of the SDK: the preprocessor + binary toolchain + runtime, so that the result
#    is a complete, usable Pokémon Mini SDK (not just the codegen). Each step is its own idempotent
#    component script — they are also invoked lazily by the test/smoke scripts — and is a fast no-op
#    once built, so re-running build.sh after the first full build only re-makes the compiler above.
#    The heavy one is sdcpp (a GCC-cpp fork); --fresh rebuilds it. Order matters: the runtime is
#    compiled through both the sdcc driver and sdas88, so it must come last.
echo ">> sdcpp (preprocessor)";        "${REPO}/scripts/build-sdcpp.sh"
echo ">> sdas88 (assembler)";          "${REPO}/scripts/build-sdas.sh" as88
echo ">> sdld88 (linker)";             "${REPO}/scripts/build-sdld.sh"
echo ">> romgen (.ihx -> .min)";       "${REPO}/scripts/build-romgen.sh"
echo ">> runtime (crt0 + s1c88.lib + headers)"; "${REPO}/scripts/build-runtime.sh"

echo
echo ">> SDK ready under ${SDCC}/"
"${SDCC}/src/sdcc" --version 2>&1 | head -3 || true
echo ">>   compiler : ${SDCC}/src/sdcc -ms1c88 ..."
echo ">>   bin/      : sdcpp, sdas88, sdld88, romgen (+ sdcc-family tools)"
echo ">>   try       : make -C examples/hello run"
