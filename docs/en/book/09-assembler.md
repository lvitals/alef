# Chapter 9. The assembler

`alef-as` turns assembly text into an `Obj6` object (Chapter 10). It is small by design because everything architecture-specific is data in the architecture table (Chapter 8). It is used in three ways: as a stand-alone program (`alef-as -march=<arch> file.s`), invoked by the driver for `.s` inputs and for the text produced by back-ends that emit assembly, and as a library (`asmlib.c`) linked into the compiler to encode inline assembly.

## 9.1 Structure

| File | Role |
|---|---|
| `alef-as/parse.c` | Line parser: labels, directives, mnemonic and operands into a statement array. |
| `alef-as/encode.c` | Encoder: looks up the mnemonic and operand shapes in the generated table, emits bytes and relocations, resolves labels in two passes. |
| `alef-as/asmlib.c` | The same machinery as a library. |
| generated `<arch>.tab.h` | The table compiled by `tab2c`. |

The encoder implements the two encoding styles of the table (`bytes`, `fields`) and nothing else. What it knows of a processor beyond its table is little: how a REX prefix and a ModRM byte are made, the AT&T names of the x87 subtractions and divisions (Section 9.2), and which `Obj6` relocation each relocation name of the table is.

## 9.2 Source language

**Statements.** One per line: `[label:] [mnemonic operand, operand, …]` or a directive. Comments start with `;`, `#` or `//` according to the architecture's convention. Source text is lower-cased before lookup, so mnemonics and register names are case-insensitive.

An x86-64 memory operand is `[base]`, `[base+disp]` or `[base+index*scale+disp]`, with a scale of 1, 2, 4 or 8 and any index but `rsp`.

**Directives.** `.text`, `.data`, `.bss`, `.globl name`, `.byte`, `.ascii`, `.zero`/`.space`/`.skip`, `.align`/`.p2align`, and the GAS directives the C library's assembly needs; comments, local labels and the prefixes GAS uses are accepted. `.bss` has its own `Obj6Bss` offset space and records only its memory size in the object header, with no payload bytes. The linker page-aligns each input BSS region and zero-fills it in the final image. **Symbol visibility defaults to local**: a label is exported only after `.globl`; a `main:` without `.globl` makes the linker report "no `main` symbol found".

**Operands.** Registers, immediates (constant expressions), labels, and memory references `[base + index*scale + disp]` (Intel-style for text emitted by the compiler) or `disp(base,index,scale)` (AT&T style, used by inline assembly and the C library's assembly files, together with `%reg`, `$imm`, `%fs:` segment overrides, `%st(N)`, `%ah`/`%ch` and size suffixes). The SIB byte is generated whenever the base register is `rsp`/`r12` (encoding 4), where ModRM alone cannot express it. Indirect jumps and calls, RIP-relative addressing and GAS-style constant expressions are supported.

**Instruction lookup.** All records of a mnemonic are tried in table order; the first whose operands match wins — so a more specific pattern (one that requires an immediate) must precede a more general one.

**x87 in AT&T syntax.** AT&T source swaps the names of `fsub`/`fsubr` and of `fdiv`/`fdivr` when the destination is `st(i)`: `fsub %st,%st(1)` is Intel's `fsubr st(1),st`. This is an old error of the original assembler that GNU `as` keeps and the C library's `.s` files rely on, so `alef-as` keeps it too, for AT&T lines and for the forms with no operand (`fsubrp`).

## 9.3 Two passes and relocations

The encoder assigns every label an offset in a first pass over the statement array, using fixed-size forms for branches whose target offset is not yet known, and encodes in a second pass with all label offsets known. A reference to a symbol that is not defined in the file:

* in a branch or call (a `rel8`/`rel32` operand) becomes a relocation of the record's declared kind (for x86-64 `R_X86_64_PC32`-like `RelPC32`);
* in an immediate that names a label (`mov reg64, imm64` loading an *address*) always becomes an absolute relocation (`RelAbs64`), **even for a symbol defined in the same file**, because an absolute address is known only after the linker places the sections.

The relocation placeholder written into the instruction stream is zero; this is the contract with the linker (Chapter 10) and is checked when comparing objects.

For the RISC-V fields style, the encoder walks the fields of the record's format (`walkfields()`), fills the constant ones and gives each operand's fields their bits of its value. A label of the file, as the target of a branch, is a distance; any other symbol is 0 and the relocation the record names, the second instruction of an `auipc` pair having the one `next=` says (Section 8.6).

## 9.4 Scattered immediates

RISC-V spreads the bits of an immediate over the instruction word in a pattern of each format. The table describes it, in the manual's own notation (Section 8.8.2): a branch has `imm[12|10:5]` at the top of the word and `imm[4:1|11]` near the bottom, `jal` has `imm[20|10:1|11|19:12]`. `isa_field_bits()` (`isa/roles.c`) gathers the bits of one field.

The linker patches the same bits when it resolves a relocation, with the helpers of `objfmt/riscv_reloc.h`, since it does not read the tables. The unit test `test_isa_fields` checks that both put every value of every format in the same place.

## 9.5 Correctness pitfalls the assembler defends against

These are properties the implementation enforces, each learned from a real defect.

* **Immediate ranges.** A role such as `imm32` must match an immediate only if the value *fits in 32 bits* — the union of the signed and unsigned 32-bit ranges. An early version matched any immediate; because `mov reg64,imm32` precedes `mov reg64,imm64` in the table, a 64-bit constant took the 32-bit form and was truncated and sign-extended (it became −1). The same check applies to every role narrower than 64 bits.
* **Register widths.** A role suffix (`reg32`, `reg8`) must be checked against the *declared width* of the register operand, not just against "is a register"; otherwise `al` satisfies `reg32` and every 8- and 16-bit instruction is mis-encoded.
* **REX for byte registers.** Every `reg8` record must force a REX prefix (token `REX8`), because encodings 4–7 mean `SPL/BPL/SIL/DIL` only when a REX byte is present at all.
* **Number parsing.** A literal is parsed as the *magnitude* in unsigned arithmetic (range 0…2⁶⁴−1) and negated in unsigned arithmetic before the final cast; parsing a positive `long` first saturates at `LONG_MAX` and turns `−9223372036854775808` into `−9223372036854775807`.
* **Capacity.** The statement array must hold the largest realistic translation unit (2¹⁸ statements).
* **Addressing bases.** Memory operands must be encodable with an arbitrary base register; a hard-coded `rbp` base once corrupted the frame pointer whenever a pointer dereference had offset zero.

## 9.6 Verification

The assembler is tested by hand-written assembly programs that assemble, link and run and check the exit code (data with `.data`/`.byte`/`.ascii`, SIB addressing through `rsp` and `r12`, `lea` with RIP-relative addressing followed by an indirect call, cross-section references), by encodings checked against the ISA specification, by the complete set of the 30 x86-64 assembly files of the C library (all assemble), and by the end-to-end suites of Chapter 14. For RISC-V, small programs exercising I-, R- and B-type instructions in both branch directions, calls (`jal`/`jalr`) and unconditional jumps run under `qemu-riscv64` and return deliberately non-trivial exit codes (42, 7) so that an "all-zero instruction" defect cannot pass by accident; `addi a0,zero,5` encodes as `13 05 50 00`, `add a0,a0,a0` as `33 05 a5 00`, matching the reference encodings. Z80 programs cover CB/ED prefixes, IX/IY displacements and the undocumented opcodes.
