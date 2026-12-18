# Alef — a native, retargetable compiler toolchain

[![CI](https://github.com/lvitals/alef/actions/workflows/ci.yml/badge.svg)](https://github.com/lvitals/alef/actions/workflows/ci.yml)

*[Leia em português](README.pt-BR.md)*

This repository contains a complete compiler toolchain for
[Alef](https://en.wikipedia.org/wiki/Alef_(programming_language)), the
concurrent systems language Phil Winterbottom designed for Plan 9 from Bell
Labs, and for **C** (C89 to C11, with the GNU extensions real code uses). It
is written in portable C99, compiles itself, and needs no external assembler
or linker.

It is built for two audiences at once:

* **Production-ready projects** — a compiler ready for production use: it
  compiles large unmodified C code bases, works as a drop-in `cc` for make,
  autotools and CMake, and generates code for several machines.
* **Teaching** — a compiler you can read: every phase of a textbook compiler
  (lexer, parser, type checker, IR, instruction selection, register
  allocation, assembler, linker, runtime) is here, in a few files each, and is
  explained in an accompanying book.

## What it does

```
   .l (Alef) / .c (C99)
      │
┌─────┼─ alefc (driver) ─────────────────────┐
│     v                                      │
│   preprocessor                             │
│     v                                      │
│   front-end        Alef + C                │
│     v                                      │
│   Alef IR                                  │
│     v                                      │
│   back-end         one per arch            │
│     v                                      │
│   alef-as          encoding tables         │
│     v                                      │
│   alef-ld                                  │
└─────┼──────────────────────────────────────┘
      v
   executable (ELF / raw image)
```

| Machines | Platforms |
|---|---|
| amd64 (x86-64) | Linux (static, dynamic, PIE, shared libraries), bare metal |
| RISC-V 64 | Linux (static, PIE), bare metal |
| Z80 family: 8080, Z80, Z180, eZ80, R800, Z280 | CP/M, bare metal (ROM images, memory maps) |

Highlights:

* **Two input languages, one front-end** — Alef (with channels, processes,
  tasks, `alt`, tuples, ADTs) and C99.
* **An intermediate representation** (the Alef IR) shared by every native
  back-end, with a verifier.
* **Machine descriptions as data** — instruction encodings live in
  `isa/tables/*.tab`, compiled at build time; the assembler contains no
  architecture-specific code.
* **Its own assembler, object format, linker and ELF writer**; its own C
  library for cross targets (`alef/libc`, with musl as its reference design).
* **`-fsanitize=undefined`**, compatible with clang's reports.

## Quick start

Requirements: a C99 compiler (`gcc` or `clang`), GNU `make`, `bison`, Linux on
x86-64. Optional: `qemu-riscv64` for the RISC-V tests.

```sh
make -j$(nproc)                 # build (the compiler builds itself in a second stage)
make -j$(nproc) test            # run every test suite

build/alefc -6 -o hello samples/01_hello.l && ./hello          # native amd64
build/alefc --target=z80-cpm -o HELLO.COM samples/01_hello.l   # a Z80 under CP/M
make build/cpm                                                 # build the CP/M emulator
build/cpm HELLO.COM                                            # run it in the emulator
```

Next steps are in [Getting started](docs/en/getting-started.md).

## Documentation

All documentation is in [`docs/`](docs/README.md), in English and in Brazilian
Portuguese.

| If you want to … | read |
|---|---|
| build and try the toolchain | [Getting started](docs/en/getting-started.md) |
| find your way in the source tree | [Repository tour](docs/en/repository-tour.md) |
| learn how the compiler works | [The book](docs/en/book/README.md) |
| teach or follow a compilers course | [Study guide](docs/en/study-guide.md) |
| learn the Alef language | [User's guide](docs/en/language/users-guide.md), [reference manual](docs/en/language/reference-manual.md) |
| build an existing C project with `alefc` | [Using `alefc` as your C compiler](docs/en/using-alefc.md) |
| write firmware or ROM images | [Bare-metal builds](docs/en/design/bare-metal.md) |
| run or write tests | [Testing](docs/en/testing.md) |
| know what works and what is planned | [Project status](docs/en/project-status.md) |

## Repository layout

| Folder | Contents |
|---|---|
| `alefc/` | the driver |
| `alef-cc/` | the compiler: `frontend/`, `middle/` (IR), `backend/<arch>/`, C99 emitter |
| `target/`, `isa/` | the target model and the architecture tables |
| `alef-as/`, `objfmt/`, `alef-ld/` | assembler, object formats, linker |
| `libalef/` | the Alef libraries: the hosted runtime (`rt/`) and the standard library (`std/`) |
| `runtime/`, `libc/` | runtimes and the C library for cross targets |
| `products/`, `boards/`, `layouts/` | buildable targets, machines, memory maps |
| `tools/`, `tests/`, `samples/` | build tools and emulator, test suites, example programs |
| `docs/`, `man/` | documentation and manual pages |

The [repository tour](docs/en/repository-tour.md) explains each folder.

## Credits

* The compiler front-end is ported from the original Plan 9 Alef sources,
  preserved in [`Plan9-Archive/alef`](https://github.com/Plan9-Archive/alef).
* The language manuals are the *Alef Language Reference Manual* by Phil
  Winterbottom and the *Alef User's Guide* by Bob Flandrena, converted to
  Markdown from the original troff sources; the pages in `man/` (all but
  `man/1/alefc`) are the original Plan 9 manual pages.
* The hosted support library (`libalef/rt/common`) is adapted from
  [`anton2920/alef-plan9port`](https://github.com/anton2920/alef-plan9port),
  a backport of [plan9port](https://github.com/9fans/plan9port)'s `lib9` and
  `libbio` (MIT; see [`include/compat/LICENSE-plan9port`](include/compat/LICENSE-plan9port)).
  Its `fmt` and `utf` packages keep the Lucent Technologies notice of Rob
  Pike and Ken Thompson.
* `alef/libc` takes [musl](https://musl.libc.org/) as its reference
  design: its layout by
  architecture and platform, its headers and its separation of the portable
  core from the operating system follow musl's. Our thanks to the musl
  authors for a C library clear enough to learn from.
* The CP/M emulator used by the tests (`tools/cpm/`) is K. Murakami's CP/M
  program executor; its notice is in `tools/cpm/cpm.c`.

## License

The Alef toolchain is released under the [MIT license](LICENSE). The parts
adapted from other projects, listed above, keep their authors' notices.
