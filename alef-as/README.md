# alef-as — the table-driven assembler

`alef-as` turns assembly text (`.s`) into a relocatable object file in the
toolchain's own format, Obj6 (`objfmt/obj6.c`). It is **table-driven**: it
contains no knowledge of any particular instruction set. Every mnemonic,
operand form and encoding comes from the architecture table
`isa/tables/<arch>.tab`, compiled at build time by `tools/tab2c`.

The full explanation is in the book: [Chapter 8](../docs/en/book/08-tab-format.md)
(the table format) and [Chapter 9](../docs/en/book/09-assembler.md) (the
assembler).

## Usage

```sh
build/alef-as -march=<arch> [-mcpu=<cpu>] -o prog.o prog.s
build/alef-ld -o prog prog.o
```

Architectures: `x86_64`, `riscv64`, `z80`, `8080`, `z180`, `ez80`, `r800`,
`z280`. You rarely call `alef-as` directly: `alefc` invokes it for `.s`
inputs and for back-ends that emit assembly text.

`alef-as` never writes an executable and knows nothing about load addresses
or entry points — that is the linker's job. The entry point of a program is
the global symbol `main` (or the one given to `alefc -e`).

## How it works

```
 .s text ─▶ parse.c ─▶ statements ─▶ encode.c ─────────────▶ obj6write() ─▶ .o
                                       │  ▲
                        match operands │  │ encoding rule
                                       ▼  │
                          isa/tables/<arch>.tab (compiled by tab2c)
```

| File | Role |
|---|---|
| `parse.c`, `parse.h` | lexes and parses the source into statements: labels, directives, instructions with typed operands |
| `encode.c`, `encode.h` | pass 1 assigns an offset to every label; pass 2 finds the one table rule that matches each instruction's operands and emits its bytes or bit fields, recording a relocation when a value is not known yet |
| `asmlib.c`, `asmlib.h` | the assembler as a library: the compiler links it to assemble GNU inline-`asm` blocks with the same tables |
| `main.c` | command line, writes the Obj6 object |

The encoder implements the two encoding styles of the table format:
**bytes** (variable-length byte streams, such as x86-64 and the Z80 family)
and **fields** (fixed-width words with bit fields, such as RISC-V).

## Directives

Sections: `.text`, `.data`, `.rodata`, `.bss`, `.section`, `.init_array`,
`.fini_array`.
Data: `.byte`, `.word`, `.quad`, `.ascii`, `.asciz`, `.string`, `.zero`,
`.space`, `.skip`, `.incbin`, and the Zilog spellings `.db`, `.dw`, `.defb`,
`.defw`, `.defs`, `.ds`.
Symbols: `.globl`/`.global`, `.local`, `.weak`, `.hidden`, `.type`, `.size`,
`.set`/`.equ`.
Layout: `.align`, `.balign`, `.p2align`, `.org`, `.phase`/`.dephase`.
Macros and repetition: `.macro`/`.endm`, `.rept`/`.irp`/`.endr`,
`.include`.
Debug information: `.file`, `.loc`, `.cfi_*`.
Z80 family: `.relax` (lets the assembler choose `JR` when a target is in
range).

## Tests

```sh
make test-asm        # assemble, link and run hand-written programs
make test-libc-asm   # assemble the C library's assembly sources
```

Programs are checked by their exit status, like the native test suite. An
unsupported instruction or addressing mode is always an error with a
message — never silently wrong bytes.
