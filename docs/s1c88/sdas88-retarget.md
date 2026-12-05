# sdas88 — the S1C88 assembler backend

`sdas/as88/` is an S1C88 backend for SDCC's `sdas` assembler (the ASxxxx suite). It builds `bin/sdas88`
(`scripts/build-sdas.sh as88`) and encodes the **full practical S1C88 ISA**, every form byte-verified
against [`instruction-set.md`](instruction-set.md) Appendix A. It is the assembler the `-ms1c88` driver
runs, and because it accepts only what the S1C88 can encode it is also the **validator for the code
generator** (`scripts/validate-s1c88.sh`; the corpus gate assembles every corpus program).

Not encoded (the code generator never emits them): the `[ix+L]`/`[iy+L]` register-offset index modes, the
CE-page memory-to-memory `LD` block (60–7B), and `ld rr,pc`.

## Structure

A backend is four files over the shared `sdas/asxxsrc/` core (`asmain`/`aslex`/`asexpr`/`asout`…):

| File | Role |
|------|------|
| `s1c88.h` | Register numbers (as encoded in the opcode register fields), the addressing-mode constants (`S_*`), the instruction classes, the `R_S1C88_BANK` relocation mode, and the table declarations. |
| `s1c88adr.c` | The operand parser. `addr(esp)` decodes one operand into a mode; `admode(table)` matches a register or condition name against a table. |
| `s1c88pst.c` | The `mne[]` table: each row `{NULL, "mnemonic", class, flag, base opcode}`. The pseudo-ops (`.area`, `.module`, …) are the standard ASxxxx set. |
| `s1c88mch.c` | `machine(mp)` — the encoder: a `switch` on the instruction class that validates the operand modes and emits bytes. Plus `minit()` and the branch-size table. |

Two requirements of the framework that are easy to miss: the **last entry of `mne[]` must carry
`S_EOL`** in its flag (the loader hashes entries until it sees it), and `minit()` **must** set
`hilo = 0` (little-endian) and call `exprmasks(3)` (24-bit addresses: link addresses carry the bank or
page in bits 16–23).

## Syntax

The dialect is the one SDCC emits for sdas: `.module`/`.area`, lowercase mnemonics, `#imm`, `_label`,
parentheses for memory operands.

| Operand | Mode | Tables |
|---------|------|--------|
| `#nn`, `#mmnn` | `S_IMMED` | |
| `a b l h` | `S_R8` | `R8[]` |
| `ba hl ix iy sp` | `S_R16` | `R16[]` |
| `(hl)` `(ix)` `(iy)` | `S_INDHL` / `S_INDIX` / `S_INDIY` | |
| `d (ix)` `d (iy)` `d (sp)` | `S_IDXIX` / `S_IDXIY` / `S_IDXSP` | |
| `(hhll)`, `(label)` | `S_INDM` | |
| `(br:ll)` | `S_BRLL` | |
| `br sc nb ep xp yp ip` | `S_CREG` | `CR[]` |
| `all`, `ale` (push/pop) | `S_PALL` | `PALL[]` |

Branch conditions: `c nc z nz` (`CND[]`; all relative branches) and the CE-page conditions
`lt le gt ge v nv p m f0–f3 nf0–nf3` (`CNDE[]`; `jrs`/`cars` only).

## Instruction classes and encoding

S1C88 opcodes come in three pages (instruction-set.md App. A): **unprefixed**, **`CE`-prefixed**
(extended 8-bit, control registers, indexed modes) and **`CF`-prefixed** (16-bit arithmetic/transfer,
stack). Each class in `machine()` emits `[CE|CF,] opcode [, operands]`:

- `S_LD` — all 8- and 16-bit loads: register–register, immediate, every memory mode in both directions,
  control registers, `ld sp,…`, `ld (mem),#nn`.
- `S_ADD`/`S_ADC`/`S_SUB`/`S_SBC`/`S_CP` — 8-bit and 16-bit forms; `S_AND`/`S_OR`/`S_XOR` — 8-bit, plus
  the `(hl)`- and `sc`-destination forms.
- `S_INC`/`S_DEC`, `S_PUSH`/`S_POP` (pairs, byte registers, control registers, `all`/`ale`), `S_EX`.
- `S_ROT` (shifts, rotates, `cpl`, `neg`), `S_SWAP`, `S_BIT`, `S_INH`/`S_INHE` (inherent: `nop`, `ret`,
  `rete`, `mlt`, `div`, `sep`, `pack`, `upck`, `halt`, `slp`, …).
- `S_JP` (`jp hl`, `jp (kk)`, and `jp [cc,] target` as a synonym of `jrl`), `S_CALL` (`call (hhll)`), `S_INT`, `S_JRS`/`S_JRL`/`S_CARS`/`S_CARL`/`S_DJR`
  (relative branches).
- `S_PCALL`/`S_PJUMP` — the banked `bcall`/`bjump` pseudo-instructions. Within an area they become
  `cars`/`jrs` or `carl`/`jrl`; the size is chosen in pass 1, recorded in a bit table (one bit per
  instruction, in source order) and replayed in pass 2. Everything else gets the six-byte
  `ld nb,#bank` + long branch with an `R_S1C88_BANK` relocation on the bank byte. See
  [`banked-branch.md`](banked-branch.md).

## Macro idioms (from ASxxxx)

sdas88 has the stock ASxxxx macro processor. Two features the runtime relies on:

- **`.irp p, a,b,c …` / `.endm`** — repeat the block once per list item, substituting parameter `p`.
- **`'` (apostrophe) is the token-paste operator** — inside a macro/`.irp` body, `_irq_v'p` pastes the
  *value* of parameter `p` onto the adjacent identifier, so `.irp p,1,2` → `_irq_v1`, `_irq_v2`. It
  substitutes only macro/irp parameters, not ordinary symbols. This is how `device/lib/s1c88/crt0.s`
  generates the cartridge IRQ slot table (`bjump _irq_v'n` + `.globl _irq_v'n`, each `.org`-pinned) from
  a single `.irp`.

## The branch displacement convention (read before touching branch emission)

The S1C88 computes a taken relative branch as **PC ← PC(after full fetch) + disp − 1** (Epson §4.3.3
`JRS rr → PC←PC+rr+1`). So a displacement is **relative to the address of its own last byte**: an 8-bit
`rr` is relative to the `rr` byte, a 16-bit `qqrr` to its second byte. That is one byte earlier than the
address after the field, which is the base the linker uses for a PC-relative (`R_PCR`) relocation.

Every relative displacement is emitted as an `R_PCR` relocation — also for a target in the same area,
because the linker may remove bytes between a branch and its target — with a **+1 addend** that accounts
for the difference in base (`outpcr()` in `s1c88mch.c`). `scripts/branch-smoke.sh` locks every branch
form (jrs/cars/jrl/carl/djr, forward and backward) byte for byte; run it whenever branch emission or the
linker's relocation code changes.
