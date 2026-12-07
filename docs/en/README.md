# Alef toolchain documentation (English)

*[Leia em português](../pt-BR/README.md)*

The documentation is organised by what you want to do.

## Start here

| | |
|---|---|
| [Getting started](getting-started.md) | build, test, compile your first programs for Linux, RISC-V and a Z80 |
| [Repository tour](repository-tour.md) | every folder, what it holds, and a glossary of names that look alike |

## Learn

| | |
|---|---|
| [The book](book/README.md) | how the compiler works, chapter by chapter, from the lexer to the linker |
| [Study guide](study-guide.md) | a compilers course mapped onto the book and the code, with exercises and a 14-week schedule |
| [User's guide](language/users-guide.md) | the Alef language, by example |
| [Reference manual](language/reference-manual.md) | the Alef language, precisely |
| [C99 overview](language/c99-overview.md) | a checklist of everything C99 defines |

## Use

| | |
|---|---|
| [Using `alefc` as your C compiler](using-alefc.md) | make, autotools and CMake; static and dynamic; UBSan |
| [Bare-metal builds](design/bare-metal.md) | firmware and ROM images: products, boards, memory maps |
| [Testing](testing.md) | running the suites, reading failures, adding tests |

## Design notes

| | |
|---|---|
| [Targets and packaging](design/targets-and-packaging.md) | architecture, ABI, platform, product, board: how a target is put together |
| [The Z80 family](design/z80-family-cpus.md) | 8080, Z80, Z180, eZ80, R800 and Z280 as six architectures |
| [ELF object input](design/elf-object-input.md) | linking objects produced by other compilers |

## Status

| | |
|---|---|
| [Project status and roadmap](project-status.md) | what works, what is open, what comes next |

Third-party manuals and specifications are in [`../reference/`](../reference/README.md).
Manual pages are in [`../../man/`](../../man/).
