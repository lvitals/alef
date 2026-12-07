# The Z80 family CPUs in Alef

A reference for the six processors of the family. For each CPU: what it adds
to the processor it descends from, what the toolchain uses of that today, how
the `tools/cpm` emulator behaves on it, and which resources it offers (or
not) to the `libalef` and `libc` libraries.

Each CPU is an architecture of its own in Alef: `isa/tables/<cpu>.tab`,
`alef-cc/backend/<cpu>/`, products `<cpu>-cpm` and `<cpu>-bare`,
`-march=<cpu>`. Table and back-end inherit from the processor the CPU
descends from: 8080 ← Z80 ← {Z180 ← eZ80, R800, Z280}.

```text
8080.tab   Intel 8080 (root: header, registers, relocations)
 └ z80.tab    Zilog Z80
    ├ z180.tab   Zilog Z180 / HD64180
    │  └ ez80.tab   Zilog eZ80 (Z80 mode)
    ├ r800.tab   ASCII R800
    └ z280.tab   Zilog Z280
```

Each generated table contains exactly the instructions its processor executes
(the inherited ones it runs, none that it does not): 8080 = 89, Z80 = 262,
Z180 = 225, eZ80 = 308, R800 = 215, Z280 = 221 records.

Sources (see [external manuals](../../reference/external-manuals.md) and the
[reference](../../reference/README.md) folder):

| CPU | Source | Note |
|-----|--------|------|
| Intel 8080 | Zilog UM0080 (the 8080 subset of the Z80) | Intel mnemonics checked against `n80` (`.8080`) |
| Zilog Z80 | Zilog UM0080 (*Z80 CPU User Manual*) | documents only the official instructions |
| Zilog Z180 | Zilog UM0050 (*Z8018x Family MPU User Manual*) | |
| Zilog eZ80 | Zilog UM0077 (*eZ80 CPU User Manual*) | Z80 and ADL modes |
| ASCII R800 | [R800 technical notes](../../reference/r800-technical-notes.md) | summary of the preliminary manual and the MSX Wiki |
| Zilog Z280 | [Z280 technical manual](../../reference/z280-technical-manual/README.md) | Appendix E lists instructions and addressing modes |

## Intel 8080

- **Instruction set:** the base of the family. Registers A, B, C, D, E, H, L
  and the pairs BC, DE, HL, SP, PSW. No index register, no relative jumps,
  no `CB`/`DD`/`ED`/`FD` prefixes, no alternate registers.
- **Flags:** F is `S Z 0 AC 0 P 1 CY`. There is no `N`, P/V is always
  parity, and `AC` after a subtraction means "no borrow".
- **Back-end (`backend/8080/`):** since there is no `IX`, the frame pointer
  lives in memory (`__z80_fp`) and each function saves it on the stack. Loops
  use `DEC B`/`JP NZ`; 16-bit copy, subtraction, comparison and shifts are
  done byte by byte. This directory also holds the *family selector* the
  other five back-ends build on, plus the slot-promotion pass, the peephole
  pass and the outliner (code shared through calls when optimising for size).
- **Runtime:** multiplication, division and floating point in software, bit
  by bit (slow: one 64-bit operation costs thousands of instructions).
- **Emulator (`-m 8080`):** strict mode, stops on any Z80-only opcode, with
  8080 flags.

## Zilog Z80 (UM0080)

- **Adds to the 8080:**
  - `IX`/`IY` registers with indexed mode `(IX+d)`/`(IY+d)`; alternate
    registers (`EX AF,AF'`, `EXX`);
  - relative jumps `JR`/`JR cc`/`DJNZ`;
  - page `CB`: `BIT`/`SET`/`RES`, rotations and shifts of any register or
    `(HL)`/`(IX+d)`;
  - page `ED`: `ADC`/`SBC HL,rr`, `NEG`, `LD rr,(nn)` for any pair,
    `IN r,(C)`/`OUT (C),r`, `IM 0/1/2`, `RETI`/`RETN`, `RLD`/`RRD`,
    `LD A,I`/`LD A,R`;
  - block instructions: `LDI`/`LDIR`/`LDD`/`LDDR`, `CPI`/`CPIR`/`CPD`/`CPDR`,
    `INI`/`INIR`/`IND`/`INDR`, `OUTI`/`OTIR`/`OUTD`/`OTDR`.
- **Undocumented (outside UM0080):** `IXH`/`IXL`/`IYH`/`IYL` (class `z80ix8`
  in the table), `SLL`, the `DD CB` copies, `IN (C)`/`OUT (C),0` and the
  `NEG`/`RETN`/`IM` aliases of page `ED` (class `z80u`).
- **Back-end (`backend/z80/`), what it uses today:** `IX` as frame pointer
  with `(ix+d)` operands, `LDIR`, `DJNZ`, `SBC HL,DE`, `BIT`/`SET`/`RES` and
  the `CB` shifts. Jumps are written long (`JP`); the assembler shortens the
  ones in reach to `JR` (`.RELAX` in `z80.tab`). The C library's `memchr` and
  `strlen` use `CPIR`.
- **Not used yet** (optimisation opportunities): `ADC HL`, `EX`/`EXX`,
  `LDDR`, and `IY` in generated code (these wait for register allocation in
  the family's selector).
- **Emulator (`-m z80`):** executes the documented and the undocumented
  instructions.

## Zilog Z180 / HD64180 (UM0050)

- **Adds to the Z80** (section "Instruction Set" of the manual):
  - `MLT ww`: unsigned 8×8 → 16 multiplication of `BC`, `DE`, `HL` or `SP`;
  - `TST g`, `TST m`, `TST (HL)`: non-destructive AND with A, flags only;
  - `TSTIO m`: non-destructive AND of a port;
  - `IN0 g,(m)` and `OUT0 (m),g`: I/O on port page 0;
  - `OTIM`, `OTIMR`, `OTDM`, `OTDMR`: block output with `C` counting along
    with `HL`;
  - `SLP`: SLEEP mode.
- **On chip** (not ISA, but it matters for the system): MMU with a 1 MB
  space, two DMA channels, ASCI/CSIO, timers.
- **Undefined op-code TRAP:** every undefined opcode raises a TRAP (bit
  `TRAP` of the ITC register, 34H). This includes `IXH`/`IXL`, `SLL`, the
  `DD CB` copies and the `ED` codes the Z80 does not document.
- **Back-end (`backend/z180/`):** `MLT` for 8-bit multiplication (one) and
  16-bit multiplication (three, by partial products). `TST` is a peephole
  candidate; I/O and `SLP` belong to the assembler and the system runtime,
  not to the code generator.
- **Runtime:** 64-bit multiplication by 16×16→32 partial products, each made
  of four `MLT` (`runtime/bare/z180/rtsoft_mul.s`).
- **Emulator (`-m z180`):** executes the instructions above and stops (TRAP)
  on any opcode undefined on the Z180.

## Zilog eZ80 (UM0077)

- **Two modes:**
  - **Z80** (ADL=0): 16-bit addresses inside a 64 KB bank (`MBASE`);
  - **ADL** (ADL=1): multibyte registers, 24-bit `SP` and `PC`, a linear
    16 MB space.

  Alef implements the Z80 mode. ADL is a different data model and will be a
  separate architecture with its own ABI (see
  [project status](../project-status.md#4-future-work)).
- **Adds to the Z180** (in Z80 mode):
  - `LEA rr,IX/IY+d`, `PEA IX/IY+d`;
  - 16-bit loads `LD rr,(HL)`/`LD (HL),rr` and `LD rr,(IX/IY+d)`/
    `LD (IX/IY+d),rr`;
  - `LD I,HL`/`LD HL,I` (16-bit I; `LD HL,I` changes S and Z);
  - `STMIX`/`RSMIX`;
  - block instructions `INI2`…`OTD2R` and `INIRX`/`INDRX`/`OTIRX`/`OTDRX`;
  - `IXH`/`IXL`/`IYH`/`IYL` as documented instructions.

  Everything inherited from the Z180 applies too (`MLT`, `TST`, `TSTIO`,
  `IN0`/`OUT0`, `OTIM`…, `SLP`).
- **Pitfalls:**
  - `LD A,MB` and `LD MB,A` only take effect in ADL mode; in Z80 mode they
    are two-cycle NOPs.
  - The bytes `40`/`49`/`52`/`5B` are the suffixes `.SIS`/`.LIS`/`.SIL`/
    `.LIL`, not `LD B,B`/`C,C`/`D,D`/`E,E`.
  - Every illegal instruction raises a trap (equivalent to `RST 0`).
- **Back-end (`backend/ez80/`):** inherits the Z180's and adds `LEA HL,IX+d`
  for frame addresses, `LD HL/DE,(IX+d)` and `LD (IX+d),HL` for 16-bit
  locals, and `PEA IX+d` to pass the address of a local.
- **Runtime:** inherits the Z180's (`MLT`).
- **Emulator (`-m ez80`):** executes Z80 mode and stops on any illegal
  instruction.

## ASCII R800

- **Adds to the Z80:**
  - `MULUB A,r`: unsigned 8×8 → `HL`, 14 cycles;
  - `MULUW HL,rr`: unsigned 16×16 → `DE:HL`, 36 cycles.

  Flags for both: S and P/V cleared, Z if the product is zero, C if it
  exceeds 8/16 bits, H and N preserved.
- **Guaranteed forms:** the MSX Wiki list has 11 encodings
  (`MULUB A,A/B/C/D/E/H/L`, `MULUW HL,BC/DE/HL/SP`). The datasheet marks in red
  the ones that are not guaranteed, but the highlighting was lost in the
  transcription. Alef uses only `MULUB A,B/C/D/E` and `MULUW HL,BC/SP`; the
  other five (`MULUB A,H/L/A`, `MULUW HL,DE/HL`) are left out of the table and
  the assembler rejects them.
  - **Provenance to be confirmed:** this split comes from the original MSX
    Wiki page as remembered, not from a document in this repository. It must
    be checked against the datasheet or on real hardware before being treated
    as certain. If any of the five proves guaranteed, it goes into `r800.tab`
    with its encoding, which is already known.
- **Z80 compatibility:**
  - `IXH`/`IXL`/`IYH`/`IYL` are official;
  - `SLL` (`CB 30`) behaves like `SLA`;
  - the undocumented flag bits differ.
- **On chip:** 16-bit ALU, mapper with 24-bit physical addresses (16 MB),
  two-channel DMA. This is hardware of the MSX turbo R platform; Alef
  pointers remain 16-bit.
- **Back-end (`backend/r800/`):** `MULUB A,B` for 8-bit multiplication and
  `MULUW HL,BC` for 16-bit multiplication. There is no hardware division.
- **Runtime:** 64-bit multiplication by partial products with `MULUW HL,BC`.
- **Emulator (`-m r800`):** executes `MULUB`/`MULUW` with the flags above;
  `SLL` acts as `SLA`. It does not model bits 3 and 5 of the R800's F (which
  differ from the Z80's, with no description in the source), the FAST block
  I/O mode, the mapper or DMA.

## Zilog Z280 (Technical Manual, Appendix E)

- **Adds new instructions to the Z80:**
  - 8-bit: `MULT`/`MULTU [A,]src`, `DIV`/`DIVU [HL,]src`, `EXTS A`,
    `EX A,src`, `EX H,L`, `TSET` (in place of `SLL`);
  - 16-bit: `MULTW`/`MULTUW`, `DIVW`/`DIVUW [DEHL,]src`, `ADDW`, `SUBW`,
    `CPW`, `INCW`, `DECW`, `EXTS HL`, `NEG HL`, `LDW`, `LDA`,
    `ADD HL/IX/IY,A`;
  - 16-bit I/O: `INW`, `OUTW`, `INIW`…`OTDRW`, `TSTI (C)`;
  - control: `JAF`, `JAR`, `SC nn`, `DI`/`EI mask`, `IM 3`, `LDCTL`,
    `LDUD`/`LDUP`, `PCACHE`, `RETIL`, EPU instructions.
- **Adds addressing modes:** in most 8-bit instructions, besides R (register)
  and IR (`(HL)`):
  - RX (official `IXH`…);
  - IM (immediate), DA (direct `(nn)`);
  - X (`(IX/IY+dddd)`, 16-bit displacement);
  - SX (`(SP+dddd)`), RA/SR (PC-relative);
  - BX (base+index: `(HL+IX)`, `(HL+IY)`, `(IX+IY)`).

  Exception: `DIV`/`DIVU` have no IR mode. This is the largest potential gain
  for the code generator, because frame locals can be reached through
  `(SP+dddd)` without a frame register.
- **System:** user/system modes, MMU (16 MB), cache, mode 3 interrupts,
  division trap.
- **In Alef today:**
  - **Assembler:** `MULT`/`MULTU`/`MULTW`/`MULTUW`, `DIV`/`DIVU` (without
    `(HL)`), `DIVW`/`DIVUW`, the 16-bit immediate forms, `ADDW`/`SUBW`/`CPW`
    (register, immediate, `(nn)`), `INCW`/`DECW`, `EXTS`, `NEG HL`, `LDW`
    through `(HL)` and `(SP+dddd)`, `LDA` of `(SP+dddd)` and `(IX+dddd)`.
  - **Missing:** the other addressing modes on 8-bit instructions (Appendix E
    gives the modes but not the bytes, and `n80` is inconsistent there) and
    the system instructions.
- **Back-end (`backend/z280/`):** `MULTUW` for 16-bit multiplication,
  `DIVW`/`DIVUW` for division and remainder.
- **Runtime:** 64-bit multiplication with `MULTUW`; 64-bit division by
  `DIVUW` when the divisor fits in 16 bits.
- **Emulator (`-m z280`):** executes what the assembler assembles; a division
  by zero stops with an error (the Z280's division trap).

## Resources for libalef and libc

`libalef` (concurrency: `proc`, `task`, `chan`, `alt`, `par`) and `libc` must
compile for any architecture, but not every CPU has what a direct
implementation would use. The rule is: **the library describes what it needs
as capabilities, and each CPU (and each platform) says what it offers.** When
a resource is missing:

- if there is a slower alternative, it is that CPU's implementation (software
  instead of hardware);
- if there is none, the resource is unavailable on that target, with a clear
  error at compile or link time, never with wrong code.

| Resource | 8080 | Z80 | Z180 | eZ80 (Z80) | R800 | Z280 |
|---|---|---|---|---|---|---|
| Frame pointer in a register | no (`__z80_fp`) | `IX` | `IX` | `IX` | `IX` | `IX` (and `(SP+dddd)`) |
| Context switch (save SP + frame) | yes | yes | yes | yes | yes | yes |
| Critical section with `DI`/`EI` | yes | yes | yes | yes | yes | yes (with mask) |
| Atomic test-and-set | no | no | no | no | no | `TSET` |
| Hardware multiplication | no | no | `MLT` 8×8 | `MLT` 8×8 | `MULUB`/`MULUW` | 8 and 16 bits |
| Hardware division | no | no | no | no | no | 8 and 16 bits |
| Floating point | software | software | software | software | software | software (optional external EPU) |
| Program address space | 64 KB | 64 KB | 64 KB (MMU: 1 MB physical) | 64 KB (ADL: 16 MB) | 64 KB (mapper: 16 MB) | 64 KB (MMU: 16 MB) |
| User/system mode | no | no | no | no | no | yes |
| Undefined-opcode trap | no | no | yes | yes | no | no |

Consequences for the libraries:

- **Concurrency (`libalef`):** a cooperative context switch (saving `SP` and
  the frame pointer, which is all a function preserves) is possible on all
  six CPUs. The portable `libalef` in `runtime/alef/` implements `proc`,
  `task`, `chan`, `alt` and `par` as coroutines, with per-CPU context code in
  `runtime/alef/z80/` and `runtime/alef/8080/`; the concurrency tests
  (`tests/conc/`) run under CP/M for every processor of the family. Mutual
  exclusion uses `DI`/`EI` (all CPUs) or `TSET` (Z280). Preemption depends on a
  timer interrupt, which belongs to the platform (CP/M, a bare board), not to
  the CPU; on bare metal it waits for a board that declares its timer and
  vector.
- **Arithmetic (`libc`/`rtsoft`):** each CPU replaces the runtime members its
  hardware accelerates (`runtime/bare/<cpu>/*.s`) and inherits the others.
- **Memory:** the 64 KB space applies to all of them in the current data
  model. MMU, mapper or ADL only enter through an explicit ABI (a different
  architecture or a banking interface in the runtime), never implicitly.
- **Floating point:** `double` works in software on all six.
