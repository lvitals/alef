# External manuals and specifications

The documents below are the normative sources for the machines, formats and
languages the toolchain implements. When this documentation and a manual
disagree about a machine, the manual wins. Publishers move files from time
to time; if a link breaks, search the publisher's site for the document
number.

## Zilog Z80 family

| Document | Covers | Link |
|---|---|---|
| UM0080 — Z80 CPU User Manual | Z80 instruction set, timing, interrupts | <https://www.zilog.com/docs/z80/um0080.pdf> |
| UM0050 — Z80180 / Z180 MPU User Manual | Z180 extensions (`MLT`, `TST`, `IN0`/`OUT0`, MMU) | <https://www.zilog.com/docs/z180/um0050.pdf> |
| UM0077 — eZ80 CPU User Manual | eZ80, Z80 mode and ADL (24-bit) mode | <https://www.zilog.com/docs/um0077.pdf> |
| Z280 Technical Manual | Z280 | Markdown edition in [`z280-technical-manual/`](z280-technical-manual/README.md) |
| R800 (ASCII, MSX turboR) | R800 | Markdown notes in [`r800-technical-notes.md`](r800-technical-notes.md) |

## RISC-V

| Document | Link |
|---|---|
| Ratified specifications (unprivileged and privileged ISA) | <https://riscv.org/specifications/ratified/> |
| ISA manual sources and releases | <https://github.com/riscv/riscv-isa-manual/releases> |
| ELF psABI (calling convention, relocations) | <https://github.com/riscv-non-isa/riscv-elf-psabi-doc> — Markdown edition in [`riscv-elf-psabi.md`](riscv-elf-psabi.md) |

## x86-64

| Document | Link |
|---|---|
| System V AMD64 psABI | <https://gitlab.com/x86-psABIs/x86-64-ABI> |
| Intel 64 and IA-32 Architectures Software Developer's Manuals | <https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html> |

## Object formats and debugging

| Document | Link |
|---|---|
| System V gABI — ELF | <https://refspecs.linuxfoundation.org/elf/gabi4+/contents.html> |
| DWARF debugging standard | <https://dwarfstd.org/> |

## Languages and libraries

| Document | Link |
|---|---|
| C99 — final committee draft N1256 | <https://www.open-std.org/jtc1/sc22/wg14/www/docs/n1256.pdf> |
| musl libc (origin of `alef/libc`) | <https://musl.libc.org/> |
| GNU Bison manual (the parser generator) | <https://www.gnu.org/software/bison/manual/> |
| Alef — the original Plan 9 papers | the [reference manual](../en/language/reference-manual.md) and [user's guide](../en/language/users-guide.md) of this tree |
