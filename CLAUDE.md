# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

> **▶ Resuming / "pick up where you left off"?** This file is the entry point. TL;DR: `./scripts/dev.sh`
> confirms the build is green; `scripts/corpus-check.sh` + `scripts/emu-test.sh` + `scripts/diff-test.sh`
> are the gates (or `scripts/run-tests.sh` for all at once — it also rebuilds `s1c88.lib` with the fresh
> compiler, which the individual gates do NOT: run `scripts/build-runtime.sh` yourself after a codegen change
> or a library miscompile stays hidden behind the stale lib; `scripts/opt-test.sh` re-runs the execution
> suites under the user-facing option sets — size/speed/alloc25/nomid). **Always rebuild via the overlay
> (`dev.sh`/`corpus-check.sh`), never raw `make -C build/.../src`** (it compiles a stale copy). The numbered backlog is
> **complete** — any new work is tracked via PRs. Work via self-contained PRs (meaningful names);
> **`main` is protected** — direct push blocked, the `ci` **build & test** check must be green to merge
> (reviews not required).

## Project Overview

**sdcc88** retargets [SDCC](https://sdcc.sourceforge.net/) (the Small Device C Compiler) **4.5.0** to the
**Epson S1C88** — the 8-bit core of the **Pokémon Mini**. It inherits SDCC's C frontend and
machine-independent middle-end unchanged and adds one backend code-generator **port** in `src/s1c88/`.

sdcc88 is an **overlay on upstream SDCC, built with SDCC's own autotools build** (`configure` + `make`) —
*not* a reimplemented build system. `build.sh` fetches SDCC, drops our port into its tree, registers it,
and builds the compiler.

> **Status: complete and in maintenance.** `sdcc -ms1c88 game.c -o game.ihx && romgen game.ihx game.min`
> builds a bootable Pokémon Mini ROM. `src/s1c88` started as a clone of SDCC's `z80` port (the z80 register
> model fits the S1C88 well) and is fully retargeted to the real S1C88 ISA. The binary toolchain — `sdas88`
> (full ISA, byte-verified, also the codegen validator, with same-module branch relaxation), `sdld88`
> (assemble→link + **banked `bcall`/`bjump`**, linker-resolved bank switching), `romgen` (C, → flat `.min`,
> or the **MINX** `.minx` debug container — sparse ROM segments + the full source-line debug tables, spec
> `docs/s1c88/minx-format.md`, reader `minxdump`; **complete, merged via PR #37**)
> — plus the production `crt0`, `s1c88.lib`, and `<pm.h>` device header are all in place. Codegen is
> functionally complete (all numbered ABI tasks closed; native `DIV`/`MLT`; 3-byte banked function pointers;
> S1C88 **MAXIMUM-mode** call model; int×int→long widening multiply), every gate green (corpus 20/20
> byte-identical, emu-test, diff-test, run-tests), and the differential-mining suite covers integer /
> pointer / far-pointer / struct / union / fnptr / long-long / float / recursion / control-flow / bit-ops /
> mixed-width / `volatile` / libc. **A 2026-10 quality review found defects the gates missed** (see the
> `sdcc88-quality-review-2026-10` memory and the PR history); they are being fixed in priority order, one
> PR per step, each adding its regression case to `tests/{emu,diff}/cases`.
> The bundled libc covers `string.h`, `stdlib.h`, `ctype.h`, and
> `printf`/`sprintf` (`<stdio.h>`, default `putchar` → `DEBUG_OUT`).
>
> Linker cross-module relaxation (#14c) is **done and default-on** — every link reclaims same-bank
> cross-module `ld nb` bytes (opt out `SDLD_NO_RELAX=1`; `size-check.sh`'s `#14c relax` section). The
> numbered backlog is **complete** — #14e (stale-symtab), #16 (`UNIMPLEMENTED`-boundary lift), #20
> (z80-artifact scrub) and #12 (code size: dead-token cleanup done; the two size peepholes are inert on the
> corpus, parked) all closed, and #11 differential mining concluded (the suite is comprehensive). The
> backlog is **complete** — `setjmp`/`malloc` are out of scope by design (no realistic use on the device).
> Design/ABI: **`docs/s1c88/abi-decision.md`**; end-user guide:
> **`docs/s1c88/building-roms.md`**; the toolchain: `docs/s1c88/{sdas88-retarget,banked-branch}.md`.

## The codegen design (read `docs/s1c88/abi-decision.md`)

- **Register model = Faithful BA+HL:** byte GPRs `A,B,L,H`; pairs `BA`(B:A) and `HL`(H:L); index `IX,IY`
  (not byte-addressable). The z80 `C,D,E,DE` are dropped — S1C88 has no DE, and `A` doubles as BA's low byte.
- **Asm output = SDCC sdas style** (reuse the sdas/sdld assembler+linker family).
- **The retarget was done always-green incremental** — constrain the allocator, rewrite `gen.c`'s `DE`/`BC`
  scratch uses function-by-function, build + smoke-test after each batch. (It is now complete.)
- **Load-bearing invariants** (read the named abi-decision.md sections before touching these): the **EP=0
  invariant** for `__far` deref (HL+EP idiom; "Task #9"), the **MAXIMUM-mode call model** (3-byte CB:PC
  frames, caller cleanup, PCALL via `__sdcc_fptr`; "The call model"), native `DIV` shapes ("Native DIV"),
  and the **branch displacement convention** (one byte earlier than z80; `docs/s1c88/sdas88-retarget.md`).
  Runtime contract: programs provide `__sdcc_fptr:: .ds 2` in near RAM (the production crt0 does).

## Build

One-time dependencies (Debian/Ubuntu/WSL): `sudo apt-get install -y build-essential flex bison m4 gawk
libboost-dev zlib1g-dev`.

```bash
./build.sh           # fetch (cached) + overlay + patch + configure + build the whole SDK
./build.sh --fresh   # wipe build/ and rebuild the whole SDK from scratch (needed when the patch changes)
./scripts/dev.sh      # overlay current src/s1c88 + make + run the smoke test (fast inner-loop)
```

Result: a complete SDK under `build/sdcc-4.5.0/` — `src/sdcc` (the `-ms1c88` driver) plus `bin/`
(`sdcpp`, `sdas88`, `sdld88`, `romgen`), the runtime, and device headers. `sdcc -ms1c88 foo.c`
preprocesses + links for real.

`scripts/package-sdk.sh` stages that SDK as a **relocatable tarball** (`build/dist/`; bin/ + the sdcpp
`libexec/.../cc1` backend + share/sdcc + docs + the hello starter) and proves it self-contained from a
temp dir under `env -i` before tarring. CI uploads it per platform (`sdcc88-sdk-<os>-<arch>`
artifacts — linux x64/arm64/x86(-m32), darwin arm64/x64, windows x64/arm64) on every green run; pushing a `v*` tag publishes all platforms as
one GitHub Release (`.github/workflows/release.yml`, gated on the same test suite per platform). The
shell scripts + Makefiles stay portable to macOS (BSD userland: no `sha256sum`/`stat -c`/bare `sed -i`;
awk `strtonum` needs explicit `gawk`).

**Smoke-testing codegen** — the fast inner-loop is `./scripts/dev.sh`, which re-makes **only the
compiler** (not the bundled `sdcpp` preprocessor), so in that loop `sdcc foo.c` can't preprocess: feed
already-preprocessed C via `--c1mode` (reads cpp'd C on stdin, emits asm). (`./build.sh` itself builds
the full SDK, `sdcpp` included.)

```bash
build/sdcc-4.5.0/src/sdcc --version                                    # -> "SDCC : s1c88 ... 4.5.0"
printf 'int add1(int x){return x+1;}\n' | \
  build/sdcc-4.5.0/src/sdcc -ms1c88 --c1mode -o out.asm                # compile to S1C88 asm
```

> The build (compile + link) and running the freshly-built `sdcc` both work **inside the Claude Code
> sandbox** — you can iterate without `! ...`. Only `bzip2`/`sdcpp`-style not-built helpers are
> unavailable. `./scripts/dev.sh` does build + smoke-test in one shot.

## How `build.sh` works (the overlay)

The repository is laid out as **the port's contribution to the SDCC tree**: the directories the port adds
live here at their SDCC paths (`src/s1c88/`, `sdas/as88/`, `sdas/linksrc/lks1c88.{c,h}`,
`device/lib/s1c88/`, `device/include/s1c88/`, `device/include/asm/s1c88/`), and every change to a file SDCC
already has is one patch, `third_party/sdcc/s1c88-port.patch` (file list `s1c88-port.files`).
`scripts/port-tree.sh` is the single definition of that layout; all scripts source it.

1. **Fetch** SDCC 4.5.0 (cached in `build/`, sha256-verified) and extract with Python `tarfile`.
2. **Add the port**: `overlay_port` copies the port directories in, then `s1c88-port.patch` is applied with
   `patch -p1` (**not** `git apply` — `build/` is nested in this repo and `git apply` silently no-ops) and
   `autoconf` regenerates `configure` (the patch edits `configure.ac`). A checksum of the patch is stamped
   in the tree; if the patch changes, `build.sh` refuses and asks for `--fresh`.
3. **Configure** — the stock `./configure`. The port is a normal `AC_DO_PORT` (`--disable-s1c88-port`
   works), with its own assembler (`sdas88`), linker identity (`sdld88`) and `device/lib/s1c88/Makefile`.
   `--disable-device-lib` keeps the other ports' libraries out of the dev build; `LIB_TYPE=LIB` selects the
   text-index library format (no `sdar`).
4. **Build** `make -C src`, then the component scripts (`build-sdcpp.sh`, `build-sdas.sh`, `build-sdld.sh`,
   `build-romgen.sh`, `build-runtime.sh`) — thin wrappers around SDCC's own Makefiles.
   `build-runtime.sh` runs `make -C device/lib model-s1c88` (the full stock library set compiled through
   the port) and stages the result under `share/sdcc/`.

**Editing upstream files**: edit them under `build/sdcc-4.5.0/`, rebuild, test, then
`scripts/regen-port-patch.sh` (add newly touched files to `s1c88-port.files`; `--check` reports staleness).

**Upstream deliverable**: `scripts/export-upstream-patch.sh` writes `build/dist/sdcc-4.5.0-s1c88.patch`
(the port patch + all new files) and verifies it applies to a pristine tarball with no fuzz.
`scripts/other-ports-check.sh` (needs a pristine SDCC build, `PRISTINE=`) compiles, assembles and links a
C corpus for every other port with unmodified vs patched SDCC and requires identical output — run it after
any change to a shared file. S1C88 is **not** in `TARGET_Z80_LIKE`; each core site that applies names
`TARGET_IS_S1C88` explicitly, and every linker/assembler hook is guarded by the S1C88 target.

**Source standard** (the port is kept ready for upstream submission): no names or references from other
architectures, comments short and high-level — no history, dates, task numbers, or narration of decisions.

## The S1C88 port (`src/s1c88/`)

Cloned from SDCC 4.5.0's `src/z80` (file `z80.h`→`s1c88.h`; the registered `z80_port`→`s1c88_port` with
`.target="s1c88"`). The other 9 z80 variant PORT structs were pruned; it's a single-variant port that runs
the plain-z80 codegen path (`IS_Z80` is hardcoded `1`, every other variant `0` — see `s1c88.h`). Every
global symbol that used to collide with the z80 port (`z80_regs`→`s1c88_regs`, `genZ80Code`→`genS1C88Code`,
`z80_opts`→`s1c88_opts`, the peephole predicates, the asm-dialect tables, …) was **renamed to a unique
`s1c88_*` name**, so the port links cleanly alongside z80 and all other ports in one driver. The remaining
shared *type/enum* names (`Z80_OPTS`, `SUB_Z80`, the `PAIR_*` ordinals) carry no link symbol, so they're
harmless; some internal identifiers still read "z80" but are port-private.

Per-file roles: `main.c` (the `PORT s1c88_port` struct + options), `gen.c`/`gen.h` (iCode → asm, the
bulk), `ralloc.c`/`ralloc.h` + `ralloc2.cc` (register allocation; `ralloc2.cc` instantiates SDCC's generic
tree-decomposition allocator in `SDCCralloc.hpp`, which needs Boost), `s1c88.h` (sub-port enum + `IS_*`
macros), `mappings.i` (asm-dialect tables), `peep.c`/`peeph*.def` (peephole). See `src/s1c88/README.md`.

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
