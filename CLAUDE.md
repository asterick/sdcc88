# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

> **Resuming?** `./scripts/dev.sh` confirms the build is green; `scripts/run-tests.sh` runs every gate
> (corpus, emu, diff, smoke) and rebuilds `s1c88.lib` with the fresh compiler first. The individual gates
> (`corpus-check.sh`, `emu-test.sh`, `diff-test.sh`) do NOT rebuild the library: run
> `scripts/build-runtime.sh` yourself after a codegen change or a library miscompile stays hidden.
> `scripts/opt-test.sh` re-runs the execution suites under the user-facing option sets
> (size/speed/alloc25/nomid). **Always rebuild through the scripts (`dev.sh`/`corpus-check.sh`/
> `run-tests.sh`), never raw `make -C build/sdcc/src`** — the scripts first copy the port sources into the
> build tree; a bare `make` compiles a stale copy. Work goes through PRs; **`main` is protected**.

## Project Overview

**sdcc88** is an [SDCC](https://sdcc.sourceforge.net/) (Small Device C Compiler) port for the **Epson
S1C88** — the 8-bit core of the **Pokémon Mini**. It uses SDCC's C frontend and machine-independent
middle-end unchanged and adds the `s1c88` target: a code generator, the `sdas88` assembler, the `sdld88`
linker identity, and the runtime library. `sdcc -ms1c88 game.c -o game.ihx && romgen game.ihx game.min`
builds a bootable Pokémon Mini ROM.

The port is based on **SDCC trunk, Subversion r17348 (version 4.6.5)** and is kept as a contribution to
the SDCC tree, built with SDCC's own `configure` + `make`. The project is complete and in maintenance;
the port is kept ready for upstream submission.

- **Toolchain:** `sdas88` (full practical ISA, byte-verified; also the codegen validator), `sdld88`
  (banked `bcall`/`bjump` resolution, with removal of redundant bank switches and vector-slot reordering
  always on), `romgen` (→ flat `.min`, or the **MINX** `.minx` debug container; spec
  `docs/s1c88/minx-format.md`, reader `minxdump`).
- **Runtime:** `crt0` (cartridge header + startup), `<pm.h>`, and `s1c88.lib` — the **full stock SDCC
  library set** compiled through the port (integer/long/long long support, float + libm, the whole libc
  incl. `malloc` with a 256-byte default heap in `device/lib/s1c88/heap.s`, the `printf` family, `strto*`,
  `qsort`/`bsearch`, wide-char, and `setjmp`/`longjmp` in `device/lib/s1c88/setjmp.s`, `jmp_buf` = 7 bytes).
  The default `putchar` writes to the emulator's `DEBUG_OUT`.
- **Docs:** design/ABI `docs/s1c88/abi-decision.md`; end-user guide `docs/s1c88/building-roms.md`;
  toolchain `docs/s1c88/{sdas88-retarget,banked-branch}.md`.
- **Known upstream (not port) issue:** SDCC misfolds `u > 0x8000000000000000ULL` for `unsigned long long`,
  which breaks the stock `strtoll` on negative input on every target.

## The codegen design (read `docs/s1c88/abi-decision.md`)

- **Register model:** byte GPRs `A,B,L,H`; pairs `BA`(B:A) and `HL`(H:L); index `IX,IY` (not
  byte-addressable; `IX` is the frame pointer). `A` doubles as BA's low byte.
- **One calling convention:** register arguments by type priority (char `A,L,H,B`; int `BA,HL,IY`; near
  pointer `HL,BA,IY`; long/float `HL:BA`), the rest on the stack; caller cleans up.
- **Asm output = SDCC sdas style**, assembled by `sdas88` and linked by `sdld88`.
- **Port options:** `--codeseg`/`--constseg`/`--dataseg`, `--no-std-crt0`, `--fno-omit-frame-pointer`;
  keywords `__at`, `__far`, `__near`, `__naked`, `__critical`, `__interrupt`; `#pragma codeseg`/`constseg`.
  `--fomit-frame-pointer` is rejected; `--no-peep` is unsupported (the peephole also legalizes
  instruction forms).
- **Load-bearing invariants** (read the named abi-decision.md sections before touching these): the **EP=0
  invariant** for `__far` deref (HL+EP idiom; "Far pointers"), the **MAXIMUM-mode call model** (3-byte
  CB:PC frames, caller cleanup, indirect calls via `__sdcc_fptr`; "The call model"), native `DIV` shapes
  ("Native DIV"), and the **branch displacement convention** (base one byte earlier than the ASxxxx
  default; `docs/s1c88/sdas88-retarget.md`). Runtime contract: programs provide `__sdcc_fptr:: .ds 2` in
  near RAM (the crt0 does).

## Build

One-time dependencies (Debian/Ubuntu/WSL): `sudo apt-get install -y build-essential flex bison m4 autoconf
gawk libboost-dev zlib1g-dev python3`.

```bash
./build.sh           # export SDCC (cached) + add the port + configure + build the whole SDK
./build.sh --fresh   # discard build/sdcc and rebuild (needed when the port patch changes)
./scripts/dev.sh     # copy the port sources into the build tree + make + smoke test (fast inner loop)
```

Result: a complete SDK under `build/sdcc/` — `src/sdcc` (the `-ms1c88` driver) plus `bin/`
(`sdcpp`, `sdas88`, `sdld88`, `romgen`), the runtime, and device headers. `sdcc -ms1c88 foo.c`
preprocesses, compiles and links for real.

`scripts/package-sdk.sh` stages that SDK as a **relocatable tarball** (`build/dist/`; bin/ + the sdcpp
`libexec/.../cc1` backend + share/sdcc + docs + the hello starter) and proves it self-contained from a
temp dir under `env -i` before tarring. CI uploads it per platform (`sdcc88-sdk-<os>-<arch>`
artifacts — linux x64/arm64/x86(-m32), darwin arm64/x64, windows x64/arm64) on every green run; pushing a
`v*` tag publishes all platforms as one GitHub Release (`.github/workflows/release.yml`, gated on the same
test suite per platform). The shell scripts + Makefiles stay portable to macOS (BSD userland: no
`sha256sum`/`stat -c`/bare `sed -i`; awk `strtonum` needs explicit `gawk`).

**Smoke-testing codegen** — `./scripts/dev.sh` re-makes only the compiler. To look at codegen without the
preprocessor, feed already-preprocessed C via `--c1mode` (reads cpp'd C on stdin, emits asm):

```bash
build/sdcc/src/sdcc --version                                    # -> SDCC 4.6.5
printf 'int add1(int x){return x+1;}\n' | \
  build/sdcc/src/sdcc -ms1c88 --c1mode -o out.asm                # compile to S1C88 asm
```

> The build (compile + link) and running the freshly-built `sdcc` both work **inside the Claude Code
> sandbox**. The initial export of SDCC needs network access to the SourceForge Subversion server.

## Repository layout and how `build.sh` works

The repository is laid out as **the port's contribution to the SDCC tree**: the directories the port adds
live here at their SDCC paths (`src/s1c88/`, `sdas/as88/`, `sdas/linksrc/lks1c88.{c,h}`,
`device/lib/s1c88/`, `device/include/s1c88/`, `device/include/asm/s1c88/`), and every change to a file SDCC
already has is one patch, `third_party/sdcc/s1c88-port.patch` (file list `s1c88-port.files`).
`scripts/port-tree.sh` is the single definition of that layout (and of the pinned SDCC revision); all
scripts source it. Outside the SDCC tree: `tools/` (`romgen`, `minxdump`), `tests/` (emulator runner +
cases), `examples/hello/`, `docs/`.

1. **Fetch**: `scripts/fetch-sdcc.py` exports SDCC trunk r17348 over HTTP (no `svn` client) into
   `build/sdcc-r17348-pristine/`; a content digest is checked. The build tree `build/sdcc/` starts as a
   copy of it.
2. **Add the port**: `overlay_port` copies the port directories in, then `s1c88-port.patch` is applied with
   `patch -p1` (**not** `git apply` — `build/` is nested in this repo and `git apply` silently no-ops) and
   `autoconf` regenerates `configure` (the patch edits `configure.ac`). A checksum of the patch is stamped
   in the tree; if the patch changes, `build.sh` refuses and asks for `--fresh`.
   `winport_aarch64_host.patch` (Windows-on-ARM host support for the bundled preprocessor) is the only
   other patch.
3. **Configure** — the stock `./configure`. The port is a normal `AC_DO_PORT` (`--disable-s1c88-port`
   works), with its own assembler (`sdas88`), linker identity (`sdld88`) and `device/lib/s1c88/Makefile`.
   The stock ports stay enabled (the PIC ports are off: they need gputils); `--disable-device-lib` keeps
   the other ports' libraries out of the dev build; `LIB_TYPE=LIB` selects the text-index library format
   (no `sdar`).
4. **Build** `make -C src`, then the component scripts (`build-sdcpp.sh`, `build-sdas.sh`, `build-sdld.sh`,
   `build-romgen.sh`, `build-runtime.sh`) — thin, idempotent wrappers around SDCC's own Makefiles, also
   called lazily by the test scripts. `build-runtime.sh` runs `make -C device/lib model-s1c88` (the full
   stock library set compiled through the port, rebuilt whenever the compiler or assembler is newer) and
   stages the result under `share/sdcc/`.

**Editing upstream files**: edit them under `build/sdcc/`, rebuild, test, then
`scripts/regen-port-patch.sh` (add newly touched files to `s1c88-port.files`; `--check` reports staleness).

**Upstream deliverable**: `scripts/export-upstream-patch.sh` writes `build/dist/sdcc-r17348-s1c88.patch`
(the port patch + all new files) and verifies it applies to the pristine export with no fuzz (apply with
`patch -p1` in `trunk/sdcc`, then `autoconf`). `scripts/other-ports-check.sh` (needs an unmodified SDCC
build, `PRISTINE_BUILD=`) compiles, assembles and links a C corpus for every other port with unmodified vs
patched SDCC and requires identical output — run it after any change to a shared file (the PIC ports are
excluded; they need gputils). S1C88 is **not** in `TARGET_Z80_LIKE`; each core site that applies names
`TARGET_IS_S1C88` explicitly, and every linker/assembler hook is guarded by the S1C88 target.

**Source standard** (the port is kept ready for upstream submission): no names or references from other
architectures, comments short and high-level — no history, dates, task numbers, or narration of decisions.

## Tests

`scripts/run-tests.sh` — one TAP stream, currently 84 tests, all passing: 20 corpus (byte-identical codegen
against `scripts/corpus/*.c` baselines, `corpus-check.sh`), 24 emu (exit-code cases on the vendored minimon
core, `emu-test.sh`, `tests/emu/cases`), 33 diff (same C on host vs emulator, `diff-test.sh`,
`tests/diff/cases`), 7 smoke (branch encodings, instruction sizes, linker relaxation/vector slots, ROM and
MINX output). Run corpus **and** the execution suites for every codegen change. `scripts/size-check.sh`
is report-only: per-program object and linked ROM size against `scripts/corpus/{sizes,linked}.baseline`.
A fix for a miscompile adds its regression case to `tests/{emu,diff}/cases`.

## The S1C88 port sources (`src/s1c88/`)

`main.c` (the `PORT s1c88_port` struct, options, keywords, pragmas), `gen.c`/`gen.h` (iCode → asm, the
bulk), `ralloc.c`/`ralloc.h` + `ralloc2.cc` (register allocation; `ralloc2.cc` instantiates SDCC's
tree-decomposition allocator from `SDCCralloc.hpp`, which needs Boost), `peep.c`/`peep.h` + `peeph.def`
(peephole rules and the instruction read/write/size model they rely on — teach it every instruction form
the code generator emits), `mappings.i` (asm-dialect tables), `support.c`/`support.h`, `s1c88.h`.
`port.mk` turns `peeph.def` into `peeph.rul` via `SDCCpeeph.awk`.

## Reference material

**`docs/s1c88/`** is the authoritative, distilled reference (from the Epson official PDFs): architecture,
memory model, addressing modes, instruction set, the C ABI, and the assembler/linker/locator toolchain.
Start at `docs/s1c88/README.md`; the backend decisions are in `docs/s1c88/abi-decision.md`.

## Conventions

- **Work goes through self-contained PRs with meaningful names** — one PR per scope; if two changes share a
  scope, combine them into one PR that details the total change. **Branch names are
  `<github-username>/<meaningful-name>`** — prefixed with the username of the person opening the PR (e.g.
  `asterick/branch-relaxation`). **`main` is protected:** direct pushes are blocked (work via a branch +
  PR), and a PR cannot merge unless the `ci` check (the **build & test** job: `build.sh` +
  `scripts/run-tests.sh`) is **green**. Code reviews are not required, but **merging a PR requires the
  repo owner's explicit go-ahead — a green CI run alone is NOT permission to merge** (effective after the
  optimization-matrix PR that follows the CI-maintenance PR; agents: open the PR, report it ready, and
  stop). Keep each PR green on its own —
  validate with `./scripts/run-tests.sh` (or `./scripts/validate-s1c88.sh` for a focused codegen slice)
  before opening it; clearly label any intentionally-red WIP.
- **Keep the docs current as part of each PR — they must never lag behind a merged branch.** Whenever a
  branch has an outstanding PR, bring the affected docs up to date *in that PR*: the root **`README.md`**
  (the user-facing status — refresh it whenever capability/status changes) and `docs/s1c88/abi-decision.md`
  when an ABI/design decision evolves. `docs/s1c88/` is for *how the compiler and processor work*. Completed
  work and any remaining task/state are recorded in git history + commit messages + the Claude memories, not
  in a tracked backlog file (the numbered backlog is complete; there is no `TODO.md`).
