# S1C88 backend: design & ABI

> The authoritative record of the design of sdcc88's S1C88 backend: the register model, the C ABI, `__far`
> pointers and the EP=0 invariant, native `DIV`, the MAXIMUM-mode call model, and the toolchain choice.
> Everything described here is implemented and verified by the test suites.
> **Sources:** the Epson C ABI in [c-compiler.md](c-compiler.md); the S1C88 register/ISA model in
> [architecture.md](architecture.md) and [instruction-set.md](instruction-set.md).

## The port in SDCC

`s1c88` is an ordinary SDCC target (`-ms1c88`), registered in `configure.ac` with `AC_DO_PORT`
(`--disable-s1c88-port` removes it) and built next to all the stock ports in one driver. It has its own
code generator (`src/s1c88/`), assembler (`sdas88`, `sdas/as88/`), linker identity (`sdld88`, with the
target-specific part in `sdas/linksrc/lks1c88.c`) and library (`device/lib/s1c88/`, built with SDCC's
shared library makefiles).

The code generator is a single-variant port derived from SDCC's code generator for 8-bit processors with
a carry flag, byte-addressable 16-bit register pairs and non-byte-addressable index registers with
displacement addressing — the same shape as the S1C88. It shares no symbols and no target class with any
other port: **S1C88 is not a member of `TARGET_Z80_LIKE`**. Wherever SDCC's machine-independent code needs
target-specific behaviour for the S1C88 (in `SDCCast`, `SDCCicode`, `SDCClrange`, `SDCCopt`, `SDCCsymt`,
`SDCCglue`, `SDCCpeeph`, `SDCClospre`), the site names `TARGET_IS_S1C88` explicitly. All such changes to
existing SDCC files are in `third_party/sdcc/s1c88-port.patch`; `scripts/other-ports-check.sh` verifies
that they leave the output for every other target unchanged.

Port-specific options: `--codeseg`/`--constseg`/`--dataseg <name>`, `--no-std-crt0`,
`--fno-omit-frame-pointer`. Keywords: `__at`, `__far`, `__near`, `__naked`, `__critical`, `__interrupt`.
Pragmas: `#pragma codeseg`, `#pragma constseg`. There is one calling convention and no option that
reserves a register.

## Register model

| Class | Registers | Notes |
|-------|-----------|-------|
| byte GPRs | `A`, `B`, `L`, `H` | the four registers the tree-decomposition allocator assigns |
| condition | carry (in `SC`) | boolean-in-carry |
| GP pairs | `BA` (B:A), `HL` (H:L) | byte-addressable; the two 16-bit ALU pairs |
| index pairs | `IX`, `IY` | 16-bit, **not** byte-addressable; `[IX+d]` / `[IY+d]` |
| — | `SP` | stack pointer |

What the instruction set gives the code generator (instruction-set.md, "16-bit Transfer/Arithmetic"):

- **Four 16-bit registers, fully orthogonal for transfer:** `BA, HL, IX, IY` are mutually loadable, and
  each loads `#imm`, `[hhll]`, `[HL]`, `[IX]`, `[IY]`, `[SP+dd]` and stores back. 16-bit moves are cheap
  and uniform.
- **Two 16-bit ALU pairs:** only `BA` and `HL` have the full `ADD/ADC/SUB/SBC/CP` set (with each other,
  with IX/IY, and `#imm`), and only they are byte-addressable.
- **`IX`/`IY` are index-only:** limited arithmetic (`ADD/SUB` with `BA`/`HL`/`#imm`, `CP #imm`,
  `INC/DEC`), no `ADC`/`SBC`, so they cannot carry-chain. Good for pointers and the frame, not for
  multi-precision arithmetic.
- **`EX` always pivots through BA:** `EX BA,HL` / `EX BA,IX` / `EX BA,IY` / `EX BA,SP` (+ 8-bit `EX A,B`,
  `EX A,[HL]`). There is no `EX HL,IX`.
- **`A` is both the accumulator and the low byte of `BA`; `B` is its high byte.** Using `BA` clobbers `A`
  and vice versa; the allocator and every liveness test for `BA` consider both bytes.

`IX` is the frame pointer. `IY` is a free 16-bit register: it carries arguments and serves as a pointer
and as scratch. `HL` is the primary pointer (`[HL]`).

**Asm output** is SDCC's sdas dialect (`.area`/`.module`, lowercase mnemonics, `(hl)` / `d (ix)`
addressing), assembled by `sdas88`. The peephole pass (`peeph.def`, `peep.c`) is part of code generation,
not an optional optimization: it also rewrites instruction forms the S1C88 cannot encode, so `--no-peep`
is not supported. `peep.c` carries its own model of what every instruction reads, writes and how long it
is (`scripts/insn-size-check.sh` compares the sizes with `sdas88`); every instruction form the code
generator emits must be known to it.

## The C ABI

The Epson C compiler's ABI ([c-compiler.md](c-compiler.md)) is the reference design. sdcc88 follows it
where that is practical and diverges where noted; there is no object-level interoperability with the
Epson tools, so the convention only has to be consistent within sdcc88.

- **Endianness:** little-endian.
- **Type sizes:** `char` 1, `short`/`int` 2, `long` 4, `long long` 8, `float`/`double` 4 (single
  precision). Near and unqualified pointers **2 bytes**; `__far` pointers **3 bytes**; function pointers
  **3 bytes** (address, then code bank).
- **Return values:** 1 byte → `A`; 2 bytes → `BA`; 3 bytes (`__far` and function pointers) → `HL` + `A`
  (offset in `HL`, page/bank in `A` — the Epson `HLP`); 4 bytes (`long`, `float`) → `HL:BA` (HL high, BA
  low); anything larger, and every struct/union, through a hidden pointer to caller-provided storage.
- **Registers across calls:** caller-saves. `IX` (the frame pointer) is preserved by the callee.
- **Stack parameters** are pushed in reverse order and removed by the **caller** (see the call model).
- **Interrupts:** `__interrupt` functions save the registers they clobber and return via `RETE`; see the
  EP=0 invariant for the page register.
- **`setjmp`:** `jmp_buf` is 7 bytes — stack pointer (2), return address with bank (3), frame pointer (2).

### Argument passing

Arguments are assigned left to right. Each takes the first register in the priority list for its type
whose byte registers are all still free (a value in `BA` consumes `A` and `B`; one in `HL` consumes `L`
and `H`); an argument that finds none is passed on the stack.

| Type | Priority (high → low) |
|------|-----------------------|
| 1 byte (`char`) | `A`, `L`, `H`, `B` |
| 2 bytes, non-pointer (`int`/`short`) | `BA`, `HL`, `IY` |
| near pointer | `HL`, `BA`, `IY` |
| 4 bytes (`long`/`float`) | `HL:BA` |
| `__far` and function pointers, `long long`, struct/union | stack |

Functions with variable arguments take all arguments on the stack. The allocator
(`aopArgRegS1C88` in `gen.c`) is stateless: it replays arguments 1..i to find the register of argument i,
and both the caller (`genSend`) and the callee (`genReceive`) are driven by it.

For reference, the Epson priorities are: `char` → `A, L, YP, XP, H, B`; `int` → `BA, HL, IX, IY`;
`long` → `HLBA, IYIX`; near pointer → `IY, IX, HL, BA`; far pointer → `IYP, IXP, HLP`. sdcc88 diverges
permanently for everything that would need `IX` or a page register:

- `IX` never carries an argument: it is the frame pointer, set up by the callee before the arguments are
  received.
- No argument is passed in `XP`/`YP`/`EP`, and far pointers are not passed in page-register combinations.
  The allocator has no page-register model, and receiving a far pointer's page in `EP` would violate the
  EP=0 invariant on function entry.

## Far pointers and the memory model

S1C88 data paging is **linear**: a data access is physically `page × 65536 + offset16` (EP prefixes
`[HL]` and absolute `[hhll]`; XP/YP prefix `[IX]`/`[IY]` — memory-model.md §2.4.2).

- **A far pointer is a 24-bit linear physical data address**, stored little-endian in 3 bytes: bytes 0–1
  are the 16-bit offset, byte 2 **is** the EP page value. Far-pointer arithmetic is plain 24-bit integer
  arithmetic (pages are 64K-aligned and contiguous).
- **C surface:** `__far` and `__near`. Unqualified pointers are **2 bytes, untagged, and the same as
  near** (there are no runtime-tagged generic pointers). A far→near cast truncates to the offset; a
  near→far cast widens with page 0 — correct, because the near space *is* physical `0x000000–0x00FFFF`.

**The EP=0 invariant.** All near code (absolute `[hhll]`, indirect `[HL]`) assumes EP=0. Therefore every
far access sequence leaves EP zero: `ld a,<page>; ld ep,a; …access via [hl]…; ld ep,#0`. The immediate
restore form does not touch `A`, so it can run after a read lands its result in `A`. XP/YP are never
changed (far accesses go through HL+EP only); the crt0 clears EP, XP and YP at startup. An interrupt may
arrive in the middle of a far access, and EP is not part of the hardware exception save (only CB:PC and
SC are), so the `__interrupt` prologue saves EP and clears it (`ld a,ep; push a; ld ep,#0`) and the
epilogue restores it (`pop a; ld ep,a`).

**Codegen idioms:**

- far read: `<page>→A; ld ep,a; <offset>→HL; ld a,[hl]` (+ `inc hl` for multi-byte), `ld ep,#0`.
- far write: page→EP as above, value through A/B, `ld [hl],a`, `ld ep,#0`.
- 3-byte arithmetic and comparison (`p++`, `p+n`, `==`, `<`): the generic byte-wise paths.
- Far bit-fields (`genFarUnpackBits`/`genFarPackBits`): raw bytes via HL+EP; masking, shifting and sign
  extension at EP=0. Stack accesses (`push`/`pop`) are not EP-paged and are safe while EP is set.
- The high word (bytes 1..2) of a 3-byte symbolic immediate — a function's or a far object's address — is
  loaded as two byte immediates, `#>(sym)` and `#((sym) >> 16)` (`fetchImmdSlice`): `sdas88` relocates a
  shifted symbol only as a byte.

**Far objects.** `__far const` objects are emitted, with their initializers, in the area `_FAR`, which is
ROM and is linked at its physical address (`-a _FAR=0x10000` for page 1; `romgen --far=start-end` declares
the range). Writable `__far` objects go to the area `_FARDATA`; the Pokémon Mini has no RAM outside the
near space (all 4K of RAM is near), so on that machine far objects are ROM tables. Writes *through* far
pointers are legal code.

**Plain `const` data lives in the common bank.** String literals and `const` tables are placed in code
space (`_CODE`/`_HOME`) and addressed by 2-byte near pointers; the dereference is an ordinary near
`ld a,[hl]`. This is correct because the common bank is physical `0x0000–0x7FFF` (logical == physical).
For const data outside the common bank, use `__far const`. The boundary is enforced: `romgen` stops with
an error on any non-banked content past logical `0x7FFF` (that range is always the CB-selected bank
window).

**Pointer initializers** (in `SDCCglue.c`, guarded by the target): near and generic pointers are emitted
as plain 16-bit addresses; `__far` pointers and function pointers as three bytes `sym, sym >> 8,
sym >> 16`. The linker places far data at its physical 24-bit address and code at `(bank << 16) | logical`,
so the third byte is the page or the bank.

## Native DIV and MLT

`DIV` computes the **unsigned** `HL ÷ A` → quotient `L`, remainder `H`. `V` is set (and HL kept) when the
quotient exceeds 8 bits; `A = 0` raises the **hardware zero-division exception** (division by zero is
undefined behaviour in C; such a program vectors through exception processing).

**Claimed natively** (`_hasNativeMulFor` in `main.c`, which SDCC consults for `/` and `%` too — shapes
that are not claimed use the `__div*`/`__mod*` support routines, so the claims must match the code
generator exactly):

- **unsigned 8 ÷ 8** (both `unsigned char`, or a literal divisor 1..255): one `DIV` —
  `ld l,<dividend>; ld a,<divisor>; ld h,#0; div`.
- **unsigned 16 ÷ 8** (unsigned ≤16-bit dividend, same divisor classes): two chained `DIV`s (schoolbook
  base-256) — `ld b,l; ld l,h; ld h,#0; div` (L = high quotient, H = remainder),
  `[push l;] ld l,b; div [; pop h]` (L = low quotient, H = remainder). Both partial quotients fit (the
  running remainder is less than the divisor); `DIV` preserves `A` between the steps. The `push`/`pop` is
  skipped for `%` and for 1-byte results. In practice this fires for **literal** divisors (`x/10`,
  `x%10`), because C promotes a variable `unsigned char` divisor to `int`.
- **signed 8 ÷ 8** (both `signed char`, or a literal divisor 1..127; not under `--opt-code-size`, where
  the support call is smaller): branchless truncating division via the sign-mask identity
  `|x| = (x^m) - m` (`SEP` yields the mask in `B`), an unsigned `DIV` on the magnitudes, and the result's
  sign re-applied the same way.
- **Not claimed:** 16-bit divisors and anything 32-bit.

**Codegen contract** (`genDivMod` in `gen.c`): operand staging is ordered so that neither clobbers the
other (through the stack where the divisor read needs HL); a live `A` or `B` that is not an operand is
saved byte-wise around the sequence. `HLinst_ok` (`ralloc2.cc`) treats `/` and `%` like `*` — `DIV`
clobbers HL, so the allocator keeps live non-operand values out of HL across it. Corpus:
`scripts/corpus/20_div.c`.

`MLT` (`L × A → HL`) is used for 8×8 multiplication. Multiplications with an 8-bit result or by a literal
of up to 16 bits are also generated inline; the `int × int → long` widening multiply is a library routine
(`__mulsint2slong`/`__muluint2ulong`).

## The call model: MAXIMUM mode (load-bearing — read before touching calls)

**The Pokémon Mini runs the S1C88 in MAXIMUM mode: every call pushes a 3-byte `PCL PCH CB` return frame
and `RET` pops all three, restoring the caller's bank** (Epson instruction-set p.58, memory-model
§225–251). The banked `bcall`/`bjump` design depends on this: there is no compiler-side bank restore.

- **The call overhead is 5 bytes** (3-byte frame + 2-byte saved IX): stacked arguments start at `ix+5`
  in a function with a frame pointer, `sp+3` at entry.
- **The caller cleans up stack parameters.** Only `RET` can consume a 3-byte frame and restore CB; a
  callee cannot pop the return address, drop its parameters and jump back.
- **Direct calls and tail jumps** are emitted as `bcall`/`bjump`; the assembler and linker choose the
  form and insert the bank switch where one is needed ([banked-branch.md](banked-branch.md)).
- **Indirect calls:** the target's 16-bit address goes into the **`__sdcc_fptr` cell** (2 bytes of near
  RAM, provided by the crt0), the bank into NB, then the memory-indirect `call (hhll)` — the hardware
  builds and restores the full frame. Tail positions use `ld nb, a` + `jp hl` (reusing the caller's
  frame). **NB-window discipline: at most one instruction between `ld nb` and the consuming branch** —
  interrupts are held off for only one instruction after a write to NB. An indirect call is not reentrant
  against an interrupt handler that itself makes an indirect call between the store to the cell and the
  call. The cell is also used as scratch while a struct argument is pushed with both `HL` and `BA`
  holding register arguments.
- **Function pointers are 3 bytes: (low, high, bank).** Code symbols link as `(bank << 16) | logical`,
  so the third byte of `&f` — `sym >> 16` — is the bank. A function symbol used as a value (`p = f`,
  `return f`, `f == p`, `f` as an argument) is the same 3-byte immediate. Casting a 2-byte data pointer
  to a function pointer widens with bank 0 (the common bank).
- **Interrupt handlers:** the interrupt sequence pushes `CB → PCH → PCL → SC`, and `RETE` pops them all
  (and sets NB from CB).

## Toolchain: sdas / sdld

The binary handoff is **SDCC's own `sdas`/`sdld`** (its in-tree ASxxxx assembler and linker), with an
S1C88 target, rather than the Epson `as88`/`lk88`/`lc88` chain or an external assembler:

- **Assembler:** `sdas/as88/` (`s1c88.h`, `s1c88adr.c`, `s1c88pst.c`, `s1c88mch.c`) builds `sdas88`, which
  encodes the full practical ISA including the `CE`/`CF` prefix pages and the `bcall`/`bjump`
  pseudo-instructions. See [sdas88-retarget.md](sdas88-retarget.md).
- **Linker:** `sdld88` is the shared `sdld` running as the S1C88 target; everything target-specific
  (the `R_S1C88_BANK` relocation, removal of redundant bank switches, vector slots) is in
  `sdas/linksrc/lks1c88.c` and guarded by the target. See [banked-branch.md](banked-branch.md).
- **`romgen`** turns the linked Intel-HEX into a `.min` ROM or a `.minx` debug container.
- **`sdas88` is the codegen validator:** `scripts/validate-s1c88.sh <file.asm>` assembles emitted code
  and ranks any form the S1C88 cannot encode; the corpus gate requires every corpus program to assemble
  cleanly.

## Known codegen boundaries (the `UNIMPLEMENTED` traps)

`gen.c` has about 60 `UNIMPLEMENTED` sites. The macro is **not** a silent miscompile path:

```c
#define UNIMPLEMENTED do {wassertl (regalloc_dry_run, "Unimplemented"); cost (4000, 4000.0f);} while(0)
```

During the register allocator's **dry run** it assigns a prohibitive cost, so the allocator steers
around the path; it aborts loudly only if the real emission is forced into it. A program therefore
either compiles correctly or fails at build time with `Unimplemented`. Compiling the whole test battery
with the traps instrumented shows them firing only during dry runs, never during real emission; they are
kept as guards.

The kinds of shape they guard:

| Category | Where | Shape |
|---|---|---|
| Register pressure in multi-byte ALU | `genEor`/`genPlus`/`genAnd`/`genSub`/`genOr` | a wide bitwise/arithmetic operation where both pairs (BA, HL) and A/B are tied up at once |
| Value spans A+B and spills into L/H | compare paths | a compare whose operand occupies both A and B and also needs L/H |
| Permutation cycle through A | `genMove_o` | a register shuffle that routes through A but is not the plain `A<->B` swap |
| Giant struct return | `genReceive` | returning a struct larger than 255 bytes |
| HL restore vs. return in HL | `genRet` | a callee that must both restore a saved HL and return its result in HL |
