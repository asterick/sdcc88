# Building Pokémon Mini ROMs with sdcc88

This is the end-user guide: how to turn C source into a flashable Pokémon Mini `.min`
ROM with the sdcc88 toolchain. For the compiler internals see
[`abi-decision.md`](abi-decision.md); for current status see the root [`README.md`](../../README.md).

## 1. Get the SDK

**Prebuilt (Linux x64/arm64/x86, macOS arm64/x64, Windows x64/arm64):** every release on the GitHub [Releases
page](https://github.com/asterick/sdcc88/releases) ships relocatable
`sdcc88-sdk-<version>-<platform>.tar.gz` tarballs (CI also attaches them to
every green run as the `sdcc88-sdk-<platform>` artifacts). Unpack one anywhere —
no environment setup needed; the driver finds its tools, headers, and runtime
relative to its own location:

```bash
tar xzf sdcc88-sdk-<version>-linux-x64.tar.gz
sdcc88-sdk/bin/sdcc -ms1c88 game.c -o game.ihx
sdcc88-sdk/bin/romgen game.ihx game.min
```

The package carries `bin/` (`sdcc sdcpp sdas88 sdld88 romgen`), the runtime +
headers under `share/sdcc/`, this guide under `docs/`, and the `examples/hello`
starter project.

**Or build from source** — one command builds the whole toolchain from a clean
checkout:

```bash
./build.sh
```

It exports the SDCC revision the port is based on (trunk r17348, version 4.6.5), adds
the port, and builds, in order: the `sdcc` driver, the `sdcpp` preprocessor, the `sdas88`
assembler, the `sdld88` linker, the `romgen` ROM tool, and the runtime
(`crt0.rel` + `s1c88.lib` + device headers). Each step is idempotent, so re-running
`./build.sh` only re-makes what changed (`--fresh` rebuilds everything). Dependencies
(Debian/Ubuntu/WSL): `build-essential flex bison m4 autoconf gawk libboost-dev zlib1g-dev
python3`.

The result, under `build/sdcc/`, is the SDK:

```
bin/    sdcpp  sdas88  sdld88  romgen   (+ sdar/sdnm/...)
src/    sdcc                              (the -ms1c88 driver)
share/sdcc/lib/s1c88/      crt0.rel  s1c88.lib
share/sdcc/include/        the C library headers; s1c88/pm.h
```

Put `bin/` and `src/` on your `PATH` (the example Makefile does this for you).

## 2. Build a ROM

Two steps: compile/link to Intel-HEX, then pack to a flat `.min`:

```bash
sdcc -ms1c88 game.c -o game.ihx     # preprocess -> compile -> assemble -> link
romgen game.ihx game.min            # Intel-HEX -> flat Pokémon Mini ROM
```

`sdcc -ms1c88` automatically links the production `crt0` (the `"PM"` cartridge
header + interrupt vector table + C startup) and `s1c88.lib` (the compiler support
routines and the C library — see §6). The `.min` is byte 0 = physical `0x2100`; it boots on PokeMini
and real hardware.

**Want source-level debugging bundled with the ROM?** `romgen` has a second output
format: name the output `.minx` (or pass `--minx`) and it writes the **MINX
container** — a single chunk-tree binary holding the ROM as sparse segments (the
flat `.min` stays recoverable byte-identically), the symbol table, and — from
`--debug` — a sorted source-line table, function extents, the type graph, variable
locations (registers / IX-relative stack / static addresses), and the source files
themselves embedded for display. A debugging emulator can consume it with no
filesystem access and no text parsing:

```bash
sdcc -ms1c88 --debug game.c -o game.ihx
romgen game.ihx game.minx           # ROM + symbols + lines + funcs + types + vars + sources
minxdump game.minx                  # validate + inspect (--rom=out.min reconstructs)
```

Emulators and flash carts still want the flat `.min`; the `.minx` is for debuggers
and for archiving a build with its metadata intact. The format is specified in
[minx-format.md](minx-format.md); `tools/minxdump.c` is the reference reader.
Sources are found next to the `.ihx` (or via `--srcdir=`); pass `--no-src` to keep
your source text out of the file.

The simplest way is the example project, which wraps both steps in a Makefile:

```bash
make -C examples/hello          # -> examples/hello/hello.min
make -C examples/hello run      # build + run on the bundled emulator
```

Copy `examples/hello/{Makefile,hello.c}` as your project template.

## 3. The device header

`#include <pm.h>` gives the full hardware register map in Epson/SDK-style names —
no magic addresses. Examples:

```c
#include <pm.h>

PRC_MODE = MAP_ENABLE | COPY_ENABLE | MAP_24X16;  /* enable 192x128 tile map */
PRC_RATE = RATE_24FPS;
unsigned char pressed = (unsigned char) ~KEY_PAD; /* keys are active-low      */
IRQ_ENA1 |= IRQ1_TIM1_LO_UF;                       /* enable a timer interrupt */
```

It covers `SYS_*`, `SEC_*` (RTC), `TMR1_*`/`TMR2_*`/`TMR3_*`/`TMR256_*` (timers),
`IRQ_*` (controller + the `IRQ?_*` flags), `KEY_*`, `IO_*`, `AUD_*`, `PRC_*`
(graphics), `LCD_*`, the `OAM`/`TILEMAP` video RAM, and the `VEC_*` interrupt
vector numbers.

## 4. Memory map & link options

`sdcc -ms1c88` lays the program out for the Pokémon Mini common bank by default:

| Area | Address | Holds |
|---|---|---|
| `_HEADER` (absolute) | `0x2100` | cartridge header: `"PM"`, the reset and interrupt slots, `"NINTENDO"` |
| `_CODE` | `0x21D0` | code + library |
| `_HOME`, `_GSINIT`, `_INITIALIZER` | (chained) | home code, init runners, ROM copy of initialized data |
| `_DATA`, `_INITIALIZED` | `0x1000` | RAM variables and the heap (RAM is `0x1000-0x1FFF`) |

Useful options:

- `--opt-code-size` — favor size over speed.
- `--code-loc` / `--data-loc` — override the `_CODE` / `_DATA` base (rarely needed).
- `--codeseg <name>` / `--constseg <name>` / `--dataseg <name>` (or `#pragma codeseg` /
  `#pragma constseg`) — put a module's code, const data or variables in another area.
- `--no-std-crt0` — do not link the default `crt0.rel` (supply your own startup).
- `--fno-omit-frame-pointer` — always set up the frame pointer.
- When invoking the linker yourself, `sdld88 -a AREA=addr` gives an area its base address.

`--fomit-frame-pointer` and `--no-peep` are not supported.

**`const` data and banks.** Plain `const` data (strings, tables) lives in the common
bank and is read through ordinary 2-byte near pointers — so **all plain `const` data
must fit in the common bank** (`0x2100-0x7FFF`). If code + const outgrows it, `romgen`
stops with a *common-bank overflow* error rather than miscompiling. To put a large const
table in a far bank, declare it `__far const` (it lands in the `_FAR` area and is read
via the paged far-pointer path).

The **stack pointer is set by the BIOS** on reset (the S1C88 leaves SP undefined at
power-on); the crt0 deliberately does not touch it, so the stack lives wherever the
Pokémon Mini BIOS parks it.

For **banked** (>32 KiB) ROMs, put code for bank *N* in its own area (for example
`#pragma codeseg BANK1` → area `_BANK1`) and link that area at `(N<<16)|0x8000`
(`-a _BANK1=0x18000`). Calls between banks need nothing special: every call is a
`bcall`, and the linker inserts the bank switch where one is needed. `__far` ROM data
is linked at its physical address and declared to `romgen` with `--far=start-end`. See
[`banked-branch.md`](banked-branch.md) and the far-pointer section of `abi-decision.md`.

## 5. Interrupts

The cartridge ROM is read-only, so you do **not** install handlers by writing the
low-memory vector table. Instead the crt0 header has a `bjump` trampoline per cart
vector slot (`bjump _irq_v<N>` at `0x2102 + 6*N`); the BIOS forwards a hardware IRQ
to its cart slot, and the trampoline jumps to the handler symbol `_irq_v<N>`.

**To handle a vector, just declare `__interrupt(VEC_*)`** — the compiler emits
`_irq_v<N>` at the function's entry automatically, overriding the library's
do-nothing default for that one slot:

```c
#include <pm.h>
/* VEC_TIM1_LO_UF == cart slot 6 -> the compiler defines _irq_v6 here */
void on_timer1(void) __interrupt(VEC_TIM1_LO_UF) {
    ...                          /* your work */
    IRQ_ACT1 = IRQ1_TIM1_LO_UF;  /* acknowledge the source */
}
int main(void) {
    TMR1_CTRL = ...;             /* program the timer        */
    IRQ_PRI1  = PRI1_TIM1(1);    /* group priority           */
    IRQ_ENA1  = IRQ1_TIM1_LO_UF; /* enable the source        */
    __asm and sc, #0x3f __endasm;/* drop the CPU level so IRQs are accepted */
    for(;;) { }
}
```

The `VEC_*` constants in `<pm.h>` are the **cart vector slots** (0..26) — *not* the
raw hardware IRQ numbers; the PM BIOS forwards a permuted subset of the 32 hardware
IRQs to those 27 slots (see `<pm.h>` for the per-slot hardware-IRQ comments, sourced
from <https://www.pokemon-mini.net/documentation/bios/>). Handlers can live in any
bank (the trampoline `bjump` resolves it). Vectors you don't declare keep the library
default — each unresolved slot decomposes to its own standalone do-nothing `rete`.
(You may still hand-name a function `irq_v<N>` instead of using `__interrupt(N)`.)
`scripts/crt0-isr-smoke.sh` exercises this end to end.

## 6. The C library

`s1c88.lib` is the standard SDCC library compiled for the S1C88, linked automatically:

- the compiler support routines (multiplication, division, shifts for `long` and
  `long long`, single-precision `float`) and `<math.h>`;
- the C library: `<string.h>`, `<stdlib.h>`, `<ctype.h>`, `<stdio.h>` (`printf`,
  `sprintf`, …), `strtol` and friends, `qsort`/`bsearch`, the wide-character functions,
  `<setjmp.h>`;
- `malloc`/`free`/`realloc`/`calloc`, from a **256-byte default heap** in RAM. For a
  different size, assemble your own copy of `device/lib/s1c88/heap.s` with another
  size and link it with the program; it then replaces the library's. The heap is only
  linked into programs that allocate.

`printf` writes through `putchar`. The library's default `putchar` stores each byte to
the emulator debug console (`DEBUG_OUT`); real hardware has no text console, so define
your own `putchar` to draw text.

## 7. Verifying

The repo's harnesses run compiled code on the vendored emulator core:

- `scripts/driver-smoke.sh` — the full `sdcc -ms1c88 game.c` → `.min` → boot path.
- `scripts/emu-test.sh` — the execution test cases.
- `scripts/corpus-check.sh` — byte-identical codegen + clean assembly.

## 8. Limitations

- **`Unimplemented` build error.** The code generator has a few register-pressure corners where it
  stops with `Unimplemented` rather than emit wrong code. It is a **loud trap, never a silent
  miscompile**, and is not known to occur on real programs. Workaround: simplify the offending
  expression (split a wide bitwise/arithmetic operation, or reduce the number of simultaneously live
  pointers). The categories are listed in `docs/s1c88/abi-decision.md` ("Known codegen boundaries").
- **`common-bank overflow` from `romgen`.** Plain `const` data outgrew the common bank — see §4
  (use `__far const` for large tables).
- **`strtoll` on negative input** returns a wrong result. This is an SDCC issue (a constant
  comparison on `unsigned long long` is misfolded), not specific to this port.

Single-precision `float` works (add / subtract / multiply / divide / compares / int↔float casts), but is
software-emulated and slow — fine for occasional math, not for hot loops on the Pokémon Mini.
