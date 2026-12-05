#!/usr/bin/env bash
#
# build.sh — build the complete sdcc88 SDK: SDCC 4.5.0 retargeted to the Epson S1C88 (Pokémon Mini).
#
# Strategy: sdcc88 is an OVERLAY on upstream SDCC, built with SDCC's own autotools build system
# (configure + make) rather than a reimplemented build. This script fetches SDCC, drops our
# src/s1c88 port into its tree, registers the port, and builds the whole toolchain end to end:
# the `sdcc` compiler driver, the sdcpp preprocessor, the sdas88/sdld88/romgen binary tools, and
# the target runtime (crt0 + s1c88.lib + device headers). After it, `build/sdcc-4.5.0/` is a usable
# SDK: `sdcc -ms1c88 game.c -o game.ihx && romgen game.ihx game.min` builds a bootable ROM.
#
# (The per-component build-*.sh scripts under scripts/ still exist — the test/smoke scripts call
# them lazily — but you no longer need to run them by hand; build.sh does the whole SDK.)
#
# Requirements (install once, e.g. on Debian/Ubuntu/WSL):
#   sudo apt-get install -y build-essential flex bison m4 autoconf gawk libboost-dev zlib1g-dev
#
# Usage:
#   ./build.sh           # incremental: fetch (cached), overlay, configure (once), build the SDK
#   ./build.sh --fresh   # wipe build/ and rebuild the whole SDK from scratch
#
set -euo pipefail

SDCC_VER=4.5.0
SDCC_SHA256=d5030437fb436bb1d93a8dbdbfb46baaa60613318f4fb3f5871d72815d1eed80
TARBALL_URL="https://master.dl.sourceforge.net/project/sdcc/sdcc/${SDCC_VER}/sdcc-src-${SDCC_VER}.tar.bz2?viasf=1"

REPO="$(cd "$(dirname "$0")" && pwd)"
BUILD="${REPO}/build"
SDCC="${BUILD}/sdcc-${SDCC_VER}"
TARBALL="${BUILD}/sdcc-src-${SDCC_VER}.tar.bz2"

# Windows host (MSYS2/MinGW)? A few configure knobs + the sdcpp wrapper handling differ
# (see the MSYS2 mingw-w64-sdcc PKGBUILD, which this follows).
HOST_WINDOWS=
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) HOST_WINDOWS=1 ;; esac

[ "${1:-}" = "--fresh" ] && { echo ">> --fresh: removing ${SDCC}"; rm -rf "${SDCC}"; }
mkdir -p "${BUILD}"

# 1. Fetch (cached) and verify integrity.
if [ ! -f "${TARBALL}" ]; then
  echo ">> downloading SDCC ${SDCC_VER}"
  curl -fSL -A "Mozilla/5.0" "${TARBALL_URL}" -o "${TARBALL}"
fi
# sha256sum on GNU systems, shasum (perl, always present) on macOS
if command -v sha256sum >/dev/null 2>&1; then
  echo "${SDCC_SHA256}  ${TARBALL}" | sha256sum -c -
else
  echo "${SDCC_SHA256}  ${TARBALL}" | shasum -a 256 -c -
fi

# 2. Extract with Python (no dependency on a bzip2 binary).
if [ ! -d "${SDCC}" ]; then
  echo ">> extracting"
  python3 - "${TARBALL}" "${BUILD}" <<'PY'
import sys, tarfile
with tarfile.open(sys.argv[1], 'r:bz2') as t:
    try: t.extractall(sys.argv[2], filter='data')   # py3.12+
    except TypeError: t.extractall(sys.argv[2])
PY
fi

# 3. Add the port: its own directories, then its changes to existing SDCC files.
#    patch(1), not `git apply`: build/ sits inside this repository, where `git apply`
#    resolves paths against the outer repo and silently does nothing.
. "${REPO}/scripts/port-tree.sh"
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

# 4a. Windows-host portability fixes, vendored from MSYS2's mingw-w64-sdcc package (sdcc 4.5.0).
#     Both are upstream-correct and inert off-Windows (a missing <string.h> include; the
#     mingw host-config header GCC's cpp needs, fully __MINGW32__-guarded), so they are applied
#     unconditionally to keep the tree identical on every platform. Idempotent via markers.
if ! grep -q '#include <string.h>' "${SDCC}/src/SDCCattr.c"; then
  echo ">> applying winport_sdccattr_string_h.patch"
  ( cd "${SDCC}" && patch -p1 --forward < "${REPO}/third_party/sdcc/winport_sdccattr_string_h.patch" )
fi
if [ ! -f "${SDCC}/support/cpp/gcc/config/i386/xm-mingw32.h" ]; then
  echo ">> applying winport_xm_mingw32.patch"
  ( cd "${SDCC}" && patch -p1 --forward < "${REPO}/third_party/sdcc/winport_xm_mingw32.patch" )
fi
if ! grep -qF 'aarch64-*-mingw*' "${SDCC}/support/cpp/gcc/config.host"; then
  echo ">> applying winport_aarch64_host.patch"
  ( cd "${SDCC}" && patch -p1 --forward < "${REPO}/third_party/sdcc/winport_aarch64_host.patch" )
fi

# 5. Configure with every stock port enabled next to s1c88. Only the s1c88 device
#    library is built (below), so the other ports' libraries are left unconfigured;
#    LIB_TYPE=LIB selects the plain-text library index, which needs no sdar.
cd "${SDCC}"
if [ ! -f config.status ]; then
  echo ">> configure"
  if [ -n "$HOST_WINDOWS" ]; then
    # MSYS2/MinGW (per the mingw-w64-sdcc PKGBUILD): C23-default gcc breaks sdcc's
    # `typedef ... bool` (force gnu17); the config header wants the native dir
    # separator; werror trips on mingw-only warnings. -static so the shipped
    # binaries don't depend on the MinGW runtime DLLs (libstdc++/libgcc/winpthread).
    # The ada probe hangs-then-fails under clang (the CLANGARM64 environment) —
    # answer it up front (harmless under gcc).
    ./configure \
      --disable-device-lib --disable-ucsim --disable-sdcdb --disable-sdbinutils \
      --disable-non-free --disable-packihx \
      --disable-werror sdccconf_h_dir_separator='\\' \
      acx_cv_cc_gcc_supports_ada=no \
      CFLAGS='-g -O2 -std=gnu17' LDFLAGS='-static' LIB_TYPE=LIB
  else
    ./configure \
      --disable-device-lib --disable-ucsim --disable-sdcdb --disable-sdbinutils \
      --disable-non-free --disable-packihx LIB_TYPE=LIB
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
