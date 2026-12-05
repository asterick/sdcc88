# sdcc88

An **SDCC** (Small Device C Compiler) port for the **Epson S1C88**, the 8-bit core of the
**Pokémon Mini**. sdcc88 uses SDCC's C frontend and middle-end unchanged and adds an `s1c88` target: a
code generator (`src/s1c88/`), an assembler (`sdas88`), a linker (`sdld88`), and the runtime library.

The port is based on **SDCC trunk, Subversion r17348 (version 4.6.5)**, and is kept as a contribution to the
SDCC tree: this repository holds the directories the port adds, at their SDCC paths, plus one patch for the
files SDCC already has. `build.sh` exports the pinned SDCC revision, adds the port, and builds the SDK with
SDCC's own `configure` and makefiles.

> **Status: complete and in maintenance.** The full SDK builds and a multi-bank Pokémon Mini ROM compiles,
> links, and runs end-to-end:
>
> ```bash
> sdcc -ms1c88 game.c -o game.ihx && romgen game.ihx game.min
> ```
>
> The code generator emits the real S1C88 instruction set: the BA+HL register model, arguments in
> BA/HL/IY, `__far` 3-byte pointers, native `DIV`/`MLT`, and the MAXIMUM-mode call model (3-byte `CB:PC`
> return frames, 3-byte banked function pointers). `s1c88.lib` is the full stock SDCC library set compiled
> through the port: integer / `long` / `long long` support, `float` and libm, and the whole libc —
> `malloc`/`free`/`realloc`/`calloc` (256-byte default heap), the `printf` family, `strto*`,
> `qsort`/`bsearch`, wide characters, and `setjmp`/`longjmp`.
>
> Known upstream (not port) issue: SDCC misfolds `u > 0x8000000000000000ULL` for `unsigned long long`,
> which breaks the stock `strtoll` on negative input on every target.

## Get it

**Prebuilt SDK (Linux x64/arm64/x86, macOS arm64/x64, Windows x64/arm64):** grab `sdcc88-sdk-<version>-<platform>.tar.gz` from the
[Releases page](https://github.com/asterick/sdcc88/releases) (tagged releases; CI also attaches the same
tarballs to every green run as the `sdcc88-sdk-<platform>` artifacts). It's relocatable — unpack anywhere
and `bin/sdcc -ms1c88` works with no environment setup. Built by `scripts/package-sdk.sh`, which proves
the staged tree self-contained (compile + link + romgen + emulator run from a temp dir under `env -i`)
before tarring.

## Build

```bash
# one-time deps (Debian/Ubuntu/WSL)
sudo apt-get install -y build-essential flex bison m4 autoconf gawk libboost-dev zlib1g-dev python3

./build.sh                              # export SDCC + add the port + configure + build the whole SDK
build/sdcc/src/sdcc --version           # -> SDCC 4.6.5, with s1c88 among the targets
```

`./build.sh` builds the complete SDK under `build/sdcc/`: the `sdcc -ms1c88` driver plus `bin/`
(`sdcpp`, `sdas88`, `sdld88`, `romgen`), the runtime (`crt0.rel`, `s1c88.lib`), and the device headers.
`sdcc -ms1c88 foo.c` preprocesses, compiles, and links for real. The first run exports SDCC r17348 over
HTTP (no `svn` client needed) into `build/sdcc-r17348-pristine/` and checks its content digest;
`./build.sh --fresh` discards `build/sdcc/` and rebuilds (needed when the port patch changes).

The fast inner loop for codegen work is `./scripts/dev.sh` (copy the port sources into the build tree +
`make` the compiler + codegen smoke). To compile without the preprocessor, feed already-preprocessed C via
`--c1mode`:

```bash
printf 'int add1(int x){return x+1;}\n' | \
  build/sdcc/src/sdcc -ms1c88 --c1mode -o out.asm
```

## The toolchain

The binary handoff is SDCC's own `sdas`/`sdld` family, with an S1C88 target:

- **`sdas88`** — the assembler: full practical ISA, every form byte-verified against
  `docs/s1c88/instruction-set.md`, with the banked `bcall`/`bjump` pseudo-instructions. Doubles as the
  **codegen validator** (`./scripts/validate-s1c88.sh <file.asm>` rejects any form the S1C88 can't encode).
- **`sdld88`** — the linker: resolves the code bank of every `bcall`/`bjump`, and removes the bank switch
  wherever the target turns out to be reachable without one (`docs/s1c88/banked-branch.md`).
- **`romgen`** (`tools/romgen.c`) — packs the linked banks into a flat `.min` ROM, or (with a `.minx`
  output / `--minx`) into the **MINX debug container**: a chunk-tree binary holding the ROM as sparse
  segments, symbols, a sorted source-line table, function extents, the full type graph + variable
  locations (registers / IX-relative stack / static), and the embedded source files — everything a
  debugging emulator needs with no filesystem and no text parsing (`docs/s1c88/minx-format.md`;
  validated/dumped by **`minxdump`**, `tools/minxdump.c`).
- **`crt0.rel` + `s1c88.lib` + `<pm.h>`** — the cartridge startup, the support + C library, and the device
  header, installed into the driver's lib/include dirs.

## Try it

```bash
make -C examples/hello run        # builds a real ROM and runs it on the bundled emulator
```

## Tests

`./scripts/run-tests.sh` builds once and runs every suite as one TAP stream — 84 tests: 20 byte-identical
codegen (`corpus-check`), 24 on-emulator execution (`emu-test`), 33 host-vs-emulator differential
(`diff-test`), and 7 toolchain smokes. `./scripts/opt-test.sh` re-runs the execution suites under the
user-facing option sets (`--opt-code-size`, `--opt-code-speed`, `--max-allocs-per-node`,
`--nolospre --noinduction`) — also a CI job. `main` is protected — a PR can't merge unless the `ci` check
is green.

`./scripts/other-ports-check.sh` shows the port leaves every other SDCC target alone: it compiles,
assembles and links a C corpus for each stock target with an unmodified SDCC build (`PRISTINE_BUILD=...`)
and with the patched one, and requires identical output. (The PIC ports are not compared; they need
gputils.)

Port-specific compiler options are `--codeseg`/`--constseg`/`--dataseg <name>`, `--no-std-crt0` and
`--fno-omit-frame-pointer`; there is one calling convention. Two stock options are deliberately
unsupported: `--fomit-frame-pointer` (the allocator already omits the frame pointer where that is safe;
forcing it is rejected with an error) and `--no-peep` (the peephole pass also rewrites instruction forms
the S1C88 cannot encode, so without it `sdas88` rejects the output).

## Layout

The repository mirrors the SDCC tree for everything the port adds:

- `src/s1c88/` — the code generator, register allocator and peephole rules.
- `sdas/as88/` — the `sdas88` assembler backend; `sdas/linksrc/lks1c88.{c,h}` — the S1C88 part of the
  linker (banked branches).
- `device/lib/s1c88/` — `crt0.s`, the heap, `setjmp`, `putchar` and the port's library makefile;
  `device/include/s1c88/pm.h` — the device header; `device/include/asm/s1c88/` — library feature macros.
- `third_party/sdcc/s1c88-port.patch` — every change to a file SDCC already has (file list in
  `s1c88-port.files`; regenerate with `scripts/regen-port-patch.sh`).
- `build.sh` — export/add/build orchestrator; `scripts/` — build, dev, validation and test scripts.
  `scripts/export-upstream-patch.sh` writes the whole port as one patch against SDCC r17348
  (`build/dist/sdcc-r17348-s1c88.patch`; apply with `patch -p1` in `trunk/sdcc`, then `autoconf`).
- `tools/` — `romgen` and `minxdump`; `tests/` — the emulator runner and the execution/differential cases.
- `examples/hello/` — a copy-me Pokémon Mini ROM template.
- `docs/s1c88/` — how the compiler and processor work: distilled Epson references (architecture, ISA,
  addressing, memory model, toolchain) plus the design docs `abi-decision.md` (authoritative ABI),
  `building-roms.md` (end-user guide), `banked-branch.md`, and `sdas88-retarget.md`.

## License

SDCC is GPL-2.0-or-later; as an SDCC derivative, sdcc88 is GPL-compatible.
