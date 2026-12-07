# Chapter 7. The Z80 and RISC-V back-ends and the anatomy of a new target

The second and third native back-ends were written after the amd64 one and exist to test the retargeting claim of Chapter 5. They are deliberately different: RISC-V is a 64-bit load/store architecture with a large register file; the Z80 is an 8-bit accumulator machine with 16-bit addresses. Both are *simple stack/accumulator generators*: they trade code quality for a small, easily verified selector, which is the right trade for a first back-end.

Both emit **assembly text** which the shared assembler encodes from the architecture table (Chapter 9).

## 7.1 The RISC-V back-end (`alef-cc/backend/riscv64/`)

**Model.** A single accumulator machine: register `a0` is the accumulator and `a1` the secondary operand; `s0` is the frame pointer; `sp` is used freely for expression push/pop. There is no general-purpose allocator. `a0–a7` are the real ABI argument registers (the table's `.ABI CALL_INT`), which is why calls are simple. The output is an ELF64 with `e_machine = 243`, run in testing under `qemu-riscv64`; a raw `--format=bin` is not needed (unlike the Z80) because Linux user emulation is a real target.

**Selection.**

* Comparisons use RV64I's native branches (`beq bne blt bge`; **`bltu bgeu`** for the unsigned rewrites `OLO/OHI/OLOS/OHIS`) directly — simpler than x86's flag arithmetic because RISC-V compares signedness natively.
* A conditional expression as a value has no `SETcc` equivalent, so it branches (reusing `jumpfalse()`), like `OIF`.
* Multiplication and division use the M extension: `mul`, `div`, and — for unsigned dividends — `divu`, `rem`, `remu`. (`divu` rather than `div` matters: the all-ones pattern of `~(unsigned long)0` read by `div` is −1.) Shifts use the register forms `sll srl sra`, because the tree optimiser rewrites `x*2`/`x*4` into shifts and neither the table nor the selector initially had any shift.
* Address-of a *local* or parameter is `addi a0, s0, offset` (no load).
* `*p = value` must evaluate the pointer first, push it, then evaluate the value (which may contain a call that clobbers `a0`) — the same ordering `binaryregs()` uses for ordinary binary operators.
* `++`/`--` on locals and `*p` are implemented; `switch`, global variables and indirect calls follow.

**The hi20/lo12 problem.** Loading the *absolute address of a global* takes two instructions, `lui` (upper 20 bits) and `addi` (lower 12 bits). This is not just one more table entry: it needs two new relocation types (the `HI20`/`LO12_I` pair), because no existing relocation expresses "a *slice* of bits of an absolute value, placed in the field of one instruction, with the other slice in a *different* instruction". It also needs the assembler's field walker to accept a *label* as the operand of a pure immediate field, and the linker to compute the hi20/lo12 split correctly, *including the rounding adjustment* that a negative `lo12` requires (`lui` must be incremented when the low part, sign-extended, is negative). With these in place, global variables, string literals and address-of-global work, as do variadic functions and software floating point.

**External calls.** `jal` to a symbol in another object needs its own relocation type (`RelRiscvJal`), so that a multi-object library can be linked.

**Entry.** In an ELF the entry point is the `main` symbol resolved by the linker; the back-end must *not* emit a jump-to-`main` at the top of every translation unit (a habit inherited from the CP/M image layout), since a library object without `main` would then fail to assemble.

**Results.** All 146 native test programs pass under `qemu-riscv64`.

## 7.2 The Z80 back-end (`alef-cc/backend/z80/`)

The Z80 stresses three assumptions the amd64 work did not: an 8-bit datapath with 16-bit addresses (so the C data model must be `char = 1`, `short = int = pointer = 2`, `lint = 8`), no operating system to load an image, and few registers with overlapping pairs (`BC = B:C`).

**Model.** A stack/accumulator machine: every expression is evaluated in `HL`; intermediate values go to the hardware stack with `push`/`pop`; `BC` and `DE` are used only inside one sequence at a time (for instance, the multiply/divide loops use `BC` whole as a counter — never `B` and `C` holding two independent live values). Because the design keeps at most one live value per register at a time, the *register-overlap* problem that the Z80 is famous for does not arise; a future allocator that keeps values live across instructions would have to treat `BC` as interfering with `B` and `C`, `DE` with `D` and `E`, and `HL` with `H` and `L`. This is a decision of the current design, not a solved problem.

**Frames.** Parameters and automatics live in a per-invocation frame addressed through `IX`: the prologue preserves `IX`, automatics use negative offsets, parameters positive offsets above the return address, and every `return` converges on a single epilogue that restores `SP` and `IX`. Types wider than 16 bits reserve their full size in the frame. (A pitfall to know: `tydot()` rewrites access to a struct's *first* member into the whole object's node narrowed to the member's type, so a frame allocator that used the node's size would give the shared slot the *member's* size. Slots are therefore sized from the declared `Tinfo` — Section 5.8.)

**Calls.** Scalar arguments up to 16 bits are pushed right to left; the return address remains on top during the `CALL`; the callee's prologue consumes the arguments and reinstalls the return address. The result is returned in `HL`. Calls before and after the definition, several arguments, recursion and indirect calls work.

**Control flow.** Full C control flow including `switch` (case table up to 256) and `goto`; `continue` in a `switch` targets the nearest enclosing loop.

**Aggregates.** Whole-struct assignment between two lvalues of up to 255 bytes is a single `ldir` (the Z80's block-copy instruction). Compound assignment through a pointer keeps the address stable in `BC` while the arithmetic works in `HL`; it evaluates the pointer sub-expression once for the ++/-- forms and twice for compound assignment (safe when the sub-expression has no side effects).

**Wide arithmetic and floating point in software.** The Z80 has no hardware for 32/64-bit integers, multiplication or floating point. The compiler links three separately archived runtime objects — `rtsoft_data` (scratch cells), `rtsoft_long` (64-bit division and the other wide operations) and `rtsoft_float` (software floating point) — compiled by the toolchain itself into `rtsoft-z80.a`; the linker resolves archive members lazily, so only what a program calls is linked.

**Output format and bring-up.** A CP/M `.com` image has no loader that chooses an entry point, so the image begins with a jump to `main` (or, for a bare image, the code `ld sp,<stack>; jp main`). The linker's `--format=bin` writes code then data with no padding, loaded from `--org` (`0x100` for CP/M; `0` for bare metal). The emulator `tools/cpm/cpm` runs CP/M images (`-h`) and bare images (`-b[org]`).

**Table specialities.** The Z80 has no ModRM equivalent; most opcodes embed one or two 3-bit register or bit-number fields directly in a literal opcode byte (`LD r,r'` is `01DDDSSS`). The table format grew the `/f=N:W@S` token for this (Chapter 8). Because such folds are easy to get wrong (for example, folding the wrong operand of `LD (nn),HL`), every table is tested end to end against known encodings.

**Results.** All 145 native programs of the test suite that are meaningful on a bare/CP-M target pass under the emulator (one test that deliberately includes the host's real system headers is excluded as irrelevant to a bare-metal binary).

### 7.2.1 The Z80 family: one back-end per processor

The Intel 8080, Zilog Z80, Z180, eZ80 (Z80 mode), ASCII R800 and Zilog Z280 are each an architecture of their own (`-march=8080`, `z80`, `z180`, `ez80`, `r800`, `z280`; products `<cpu>-cpm`/`<cpu>-bare`), described by their own `isa/tables/<cpu>.tab` and generated by their own back-end. The back-ends inherit the way the processors descend from each other, exactly as the tables do (`.INCLUDE` of the parent's table):

- `alef-cc/backend/8080/` holds the family's instruction selector (`select.c`), which on its own emits Intel 8080 code, and the 8080 back-end (`i8080.c`). The 8080 has no index register, so the frame pointer lives in memory (`__z80_fp`) and is saved on the stack by every function the way the Z80 pushes `IX`; the frame layout is the same.
- Each other directory (`z80/`, `z180/`, `ez80/`, `r800/`, `z280/`) defines its `Backend` (with its own `TargetArchId`) and fills a `ZCpu` (`backend/8080/zsel.h`) starting from its parent's. What each processor adds to the ISA is listed in `docs/en/design/z80-family-cpus.md`, from the manuals in `docs/`; the back-ends use part of it so far:
  - Z80: `IX` and `(ix+d)`, `LDIR`, `DJNZ`, `SBC HL,DE`, the `CB` shifts. Not yet used: `JR`, `ADC HL`, `EX`/`EXX`, `CPIR`, `LDDR`, `BIT`/`SET`/`RES`, `IY`.
  - Z180 (adds `MLT`, `TST`, `TSTIO`, `IN0`/`OUT0`, `OTIM`..., `SLP`): `MLT` for the 8- and 16-bit products; the rest is I/O and system code, assembler only.
  - eZ80 in Z80 mode (adds `LEA`, `PEA`, 16-bit `LD rr,(HL)`/`(IX+d)`, block I/O, `LD I,HL`...): `LEA`, `LD HL/DE,(IX+d)`, `LD (IX+d),HL`, `PEA`. ADL mode is another data model and will be an architecture of its own.
  - R800 (adds `MULUB` 8x8 and `MULUW` 16x16): `MULUB A,B` and `MULUW HL,BC`, in the operand forms kept as guaranteed; `IXH`/`IXL` are official on it and `SLL` acts as `SLA`.
  - Z280 (adds signed/unsigned 8/16-bit multiply and divide, `ADDW`/`SUBW`/`CPW`/`INCW`/`DECW`/`EXTS`/`NEG HL`/`LDW`/`LDA`, and above all many addressing modes: immediate, direct, `(IX+dddd)`, `(SP+dddd)`, PC-relative, base-index): `MULTUW` and `DIVW`/`DIVUW`. The extended addressing modes are the largest open opportunity; the 8-bit ones still lack verified encodings.
- The runtime follows the same inheritance: a processor may replace a member of `rtsoft` with its own `runtime/bare/<cpu>/<member>.s` (the Z180's 64-bit multiply from `MLT`, inherited by the eZ80; the R800's from `MULUW`; the Z280's multiply and divide), else it takes its parent's, else the generic Alef source. Each processor's archives are built with its own `-march=`.
- Every processor has its own tests, written from its manual (`tests/cpus/<cpu>/`), and the whole native suite runs for each product under the emulator in that processor's mode (`cpm -m <cpu>`; the 8080 mode stops on any Z80 opcode, the Z180/eZ80 modes on the undocumented ones).

## 7.3 The anatomy of adding a target

The two back-ends give a concrete checklist for the next architecture.

1. **Write the table** `isa/tables/<arch>.tab` (registers with encodings and roles, ABI lists, relocation types, encoding style, instructions). Build it; `tab2c` validates it against every check of Chapter 8 at build time.
2. **Choose an encoding style** (`bytes` for byte-stream ISAs, `fields` for fixed-width ISAs). If an encoding does not fit either, extend the *grammar* of the table format with a new token — never add architecture code to the assembler.
3. **Describe the target and its data model**: add the Arch, ABI and Platform entries (and the product names) to `target/target.c`, a `TargetInfo` to `target/target_info.c` if no existing data model fits, and `libc/config/<arch>.mk`, which declares the widths of byte, pointer, `size_t`, `ptrdiff_t`, `short`, `int`, `long`, each in {8,16,32,64}.
4. **Write `alef-cc/backend/<arch>/`** defining one `const Backend` (`alef-cc/backend/backend.h`) that generates from the Alef IR (Chapter 4A). Begin with the accumulator/stack strategy of this chapter: one IR temporary, one frame cell; it needs almost nothing from the table beyond the ABI list.
5. **Register the back-end** in `alef-cc/backend/backend.c`, write its product descriptors `products/<arch>-<platform>.mk`, and add it to *both* build recipes (Section 5.9).
6. **Extend the linker only by data**: the ELF machine number is `.ELFMACHINE` in the table; a relocation that the format lacks is a new `Reloc` kind in `objfmt/reloc.h`, appended so that existing values are unchanged (a 16-bit absolute kind was added for the Z80).
7. **Provide the runtime** for missing operations (soft multiply/divide/float) as Alef or C source compiled by the toolchain itself and archived.
8. **Choose a platform** (bare, unix, cpm) for the C library (Chapter 12); nothing in the portable library sources may change.
9. **Test in three layers**: assembler tests against known encodings (independent of the C back-end), the native regression suite under an emulator, and external acceptance tests outside the repository (so that the repository's own `make test` never needs an emulator).

A late audit step checks the shared modules for architecture leakage: a grep of the assembler, linker and formats for architecture names outside the tables and the `Target` layer, followed by a manual review — for instance that `alef-as` has no `encode_<arch>.c`, that `alef-ld` has no per-architecture linker (only the application of relocation kinds and final image format), and that `libc/sources.mk` never lists an algorithm twice for two architectures. A *count* of decisions found outside the tables is tracked; the target is zero, judged by review and not merely by grep (`if (t->wordsize == 64)` used as a proxy for "this is amd64" counts as leakage).

## 7.4 Other targets considered

The 6502 was analysed and left out of scope. It has no SP-relative addressing (the hardware stack is byte-wise `PHA`/`PLA`) and its accumulator is 8 bits wide: a 16-bit addition is `CLC; ADC; ADC`, a 64-bit one `CLC` followed by eight chained `ADC` (there is no plain `ADD`; the `CLC` clears the carry-in before the first byte). A frame model would keep a simulated frame pointer in zero page, chosen as an ABI convention inside the 6502 back-end itself. The lesson recorded for future targets is that each small architecture stresses a *different* assumption (no SP-relative addressing; overlapping register pairs; …) and should not be treated as interchangeable "8-bit targets".
