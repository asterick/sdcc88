# Banked branches: `bcall` / `bjump`

How a call or jump reaches code in any bank, and how the assembler (`sdas88`) and the linker
(`sdld88`) share the work. The S1C88 bank model itself is in [`memory-model.md`](memory-model.md);
the call model the compiler builds on it is in [`abi-decision.md`](abi-decision.md).

## The bank model in one paragraph

Code is addressed by `CB:PC`. Logical `0x0000–0x7FFF` is the common area (always bank 0);
logical `0x8000–0xFFFF` is a window onto the 32 KB bank selected by `CB`. `CB` cannot be written
directly: a program loads `NB`, and a *taken* branch copies `NB` to `CB` (a not-taken conditional
branch restores `NB` from `CB`). `CARL`/`CALL` push `CB` with the return address and `RET` restores
it, so a callee in another bank returns to the caller's bank by itself.

The linker places code areas at `(bank << 16) | logical address`, so the bank of any code symbol is
bits 16–23 of its link address and its 16-bit logical address is the low word.

## The pseudo-instructions

```
bcall [cc,] target      ; ld nb,#bank(target) ; carl [cc,] target
bjump [cc,] target      ; ld nb,#bank(target) ; jrl  [cc,] target
```

`cc` is optional. The compiler uses these for every call and tail jump, because it cannot know at
compile time which bank a function lands in.

The full form is six bytes:

| Bytes | Instruction |
|---|---|
| `CE C4 bb` | `ld nb,#bb` |
| `F2 lo hi` / `E8+cc lo hi` | `carl target` / `carl cc,target` |
| `F3 lo hi` / `EC+cc lo hi` | `jrl target` / `jrl cc,target` |

The conditions with a `carl`/`jrl` form are `c`, `nc`, `z`, `nz`. The signed (CE-page) conditions
only exist for `jrs`; with one of those the assembler emits `jrs <inverse cc>,+7` in front of an
unconditional six-byte banked branch (nine bytes in all).

## What the assembler does

**Target in the current area.** The target is in the same bank by construction, so no `ld nb` is
emitted. The assembler picks `cars`/`jrs` (2 bytes) when the displacement fits in eight bits and
`carl`/`jrl` (3 bytes) otherwise. The choice is made per branch in pass 1 and replayed in pass 2,
the way the other sdas back ends with variable-size branches do it. The displacement itself is
left to the linker as an ordinary PC-relative relocation.

**Any other target** (another area, another module). The assembler emits the six-byte form with a
zero bank byte and two relocations:

- the bank byte carries the relocation mode `R_S1C88_BANK` against the target;
- the 16-bit displacement of the branch is an ordinary PC-relative word relocation. It is computed
  from the low 16 bits of both addresses, which is exactly the logical displacement.

`R_S1C88_BANK` is an extended relocation mode; `outr1be()` in `asxxsrc/asout.c` emits the one-byte
field for it. The assembler keeps the six bytes together in one T line of the object file where it
can, because the linker edits the bytes in front of the bank byte.

## What the linker does

All of it is in `sdas/linksrc/lks1c88.c`, called from `relr3()` and only for the S1C88 target.

For each `R_S1C88_BANK` relocation the linker knows the bank of the target and the bank of the
branch.

**A bank switch is needed** (the target is in another bank that is not the common area): the bank
is stored in the bank byte. Nothing else changes.

**No bank switch is needed** (same bank, or the target is in the common area):

- *In a relocatable area* the three `ld nb` bytes are removed from the output, and the code laid
  out behind them moves down by three bytes. "Behind" means the rest of that area and the
  relocatable areas the linker placed directly after it. An area given a base address with
  `-b AREA=addr`, an area behind a gap, and anything in another 64 KB block of link addresses stay
  where they are. Absolute areas never move.
- *In an absolute area* (the cartridge vector table) addresses are fixed, so the six bytes stay.
  The branch is moved to the front and the remaining three bytes become `nop`, so a dispatch
  through the vector does not execute the `nop`s:
  `jrl target ; nop ; nop ; nop`.

A `ld nb` is left in place — with the (redundant but harmless) bank of the target, or as three
`nop`s in front of the branch — in the cases where the linker cannot safely edit it:

- its three bytes are split across two T lines of the object file;
- the banked branch follows the `jrs <inverse cc>,+7` of a signed condition, whose fixed
  displacement skips all six bytes;
- the target is not comfortably inside the reach of a 16-bit displacement.

### How removal is implemented

Removing bytes changes addresses, and the linker's area and symbol tables are computed before any
relocation is looked at. `sdld88` therefore relocates the input twice:

1. **Planning** (`s1c88_plan()`, after the areas have their addresses and before any output file
   is open). All object files and the library modules they pull in are run through relocation
   once. Nothing is written; each banked branch is examined and the address of every `ld nb` that
   will be removed is recorded.
2. **Output.** The normal second pass. The tables still hold the planned (unrelaxed) addresses;
   every address is corrected at the point it is used: the load address of each T line, the value
   of each referenced symbol and area, and the bytes of the removed `ld nb` (dropped from the T
   line). The correction for an address is three bytes for every removed `ld nb` below it in the
   same run of contiguous relocatable areas.

The link map lists areas and symbols at their corrected addresses.

Because every relative branch — including the ones inside a single area — is a relocation resolved
in the output pass, displacements across removed bytes come out right without further bookkeeping.

## Placing code in banks

Bank 0 code goes in `_CODE`/`_HOME` as usual. Code for bank *N* goes in an area based at
`(N << 16) | 0x8000`: for example `#pragma codeseg BANK1` in C puts a module in area `_BANK1`,
which the linker option `-b _BANK1=0x18000` places in bank 1.

`romgen` maps each `(N << 16) | logical` link address to its place in the ROM image
(see [`building-roms.md`](building-roms.md)).

## Tests

- `scripts/branch-smoke.sh` — every branch form, assembled, linked and compared byte for byte.
- `scripts/relax-areas-smoke.sh` — which areas move when a `ld nb` is removed, and vector slots
  on both sides of a T-line boundary.
- `scripts/relax-symtab-smoke.sh` — the link map agrees with the image.
- `scripts/vec-reorder-smoke.sh` — the layout of a vector slot.
- `scripts/size-check.sh` — per-program linked size against `scripts/corpus/linked.baseline`.
- The emulator and differential suites run everything through the relaxing linker; the bank-1
  cases exercise the cross-bank form.
