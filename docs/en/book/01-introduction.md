# Part I — The language

# Chapter 1. Introduction: goals, scope and overview of the toolchain

## 1.1 Motivation

Alef was distributed with Plan 9 from Bell Labs as its concurrent systems language. It offers, at the language level, the facilities that C programmers usually obtain from libraries: lightweight processes, coroutines, typed message-passing channels with a select operation, exceptions, tuples and abstract data types. The original implementation was tied to the Plan 9 compilers (one code generator per architecture: `8`/i386, `k`/SPARC, `q`/PowerPC, `v`/MIPS) and to the Plan 9 runtime.

The goal of this work is to make the language available on contemporary systems through a toolchain that is:

* **self-sufficient** — after the compiler itself has been built (with any C99 compiler, as for any compiler), turning a source program into an executable does not call `gcc`, `clang`, `as` or `ld`;
* **operating-system agnostic** — nothing in the design ties the toolchain to a particular OS; the development and validation platform is amd64 Linux, but any system with a C99 compiler and a reasonably complete POSIX libc can host it, and targets may have no operating system at all;
* **retargetable by data** — supporting a new instruction set is primarily a matter of writing a declarative description of it, not a new encoder;
* **a real replacement for a C compiler** — `alefc` must be usable in place of `gcc`/`clang` for real C programs, not merely a decorative front-end placed in front of the usual compiler.

The last point shaped the whole design. Because real C programs and the real system headers of glibc and musl must compile, the front-end is a substantial C front-end, and Alef became, in the spirit of Objective-C over C, a language whose front-end also accepts C: *Alef as a superset of C*.

## 1.2 Non-goals

Some things are deliberately outside the scope of the project:

* the original Plan 9 code generators (they are kept only as reading material for the design of the native back-end);
* support for Plan 9's Acid debugger (`gdb`/`lldb` fill the same role);
* Windows (it would require replacing the POSIX layer of the runtime, not only the compiler);
* the Plan 9 graphics and authentication libraries (`libg`, `libframe`, `libauth`);
* a port of the Plan 9 `rfork`-based concurrency runtime on top of the POSIX runtime (the POSIX runtime already plays that role; the two would define the same symbols);
* a second, project-local stand-in for the C system headers: the toolchain consumes the real headers of glibc, musl or of its own libc, and gaps in parsing them are front-end defects to be fixed, never a reason to maintain substitutes.

## 1.3 Overview of the toolchain

The toolchain is organised like the classical compiler/assembler/linker trio (`gcc`/`as`/`ld`, `clang`/`llvm-mc`/`lld`), plus a driver.

| Component | Directory | Role |
|---|---|---|
| `alefc` | `alefc/` | Driver. Locates the other tools beside itself (overridable by environment variables), dispatches by input type and owns the final link. |
| `alef-cc` | `alef-cc/` | Compiler: front-end (`frontend/`), middle-end and Alef IR (`middle/`), back-ends (`backend/<arch>/`), and the C99 emitter (`cemit.c`). |
| `alef-as` | `alef-as/` | Table-driven assembler. |
| `alef-ld` | `alef-ld/` | Linker; also a static-library reader and ELF writer. |
| target model | `target/` | Resolution of a *target* (Arch + ABI + Platform) and the C data model (`TargetInfo`). |
| `isa` | `isa/` | Architecture tables (`tables/<arch>.tab`) and the query layer over them (`isa_target.c`). |
| object formats | `objfmt/` | The project's own `Obj6` object format, ELF32/ELF64, DWARF. |
| runtimes | `libalef/rt/`, `runtime/` | Hosted concurrency runtime (`libalef`) with formatted output, buffered I/O and UTF-8; runtimes for bare-metal and CP/M targets. |
| libraries | `libc/`, `libalef/std/` | The toolchain's own C library; the Alef standard library. |

Two code-generation paths coexist:

1. The **C99 path**. The compiler translates an Alef (or C) program into C99 and the system `cc` compiles it. This is the historical path; it exists so that the entire language, including features not yet covered by native code generation, can run anywhere a C compiler exists.
2. The **native path** (`-6`). The compiler selects machine instructions itself. For amd64 it encodes them directly; for other architectures it emits textual assembly which `alef-as` encodes using the architecture's table. `alef-ld` links the resulting objects into an ELF64 executable or a raw binary image.

The end-to-end flow of the native path is:

```
source (.l or .c)
   │  cpp (external preprocessor, fixed dialect)
   ▼
lexer ⇄ parser (LALR(1))        ─┐
   ▼                              │  front-end (alef-cc/frontend/):
AST + type checking              ─┘  shared by every target
   ▼
lowering ─► Alef IR ─► verifier  ──  middle-end (alef-cc/middle/, Chapter 4A)
   ▼
backend registry (alef-cc/backend/backend.c)
   ├─► backend/amd64   ─► machine code (direct encoder) ─► Obj6 object
   ├─► backend/riscv64 ─► assembly text ─► alef-as ─► Obj6 object
   └─► backend/<z80 family> ─► assembly text ─► alef-as ─► Obj6 object
                                                        │
                                       alef-ld ◄────────┘  (+ libraries)
                                          ▼
                               ELF executable  or  raw image (.bin, .com)
```

The driver's options follow `gcc`: `-c` compiles and assembles without linking, `-S` stops at assembly text, `-E` only preprocesses, and an output name ending in `.c` asks for the C99 translation instead of machine code. (In the original Plan 9 compiler `-c` meant something else — it turned off channel and type checks; the port adopted the `gcc` meaning so that `alefc` can be used as a drop-in `cc`, see *Using `alefc`* in the user documentation.)

## 1.4 Two source languages, one front-end

The compiler chooses its mode from the extension of the primary input: `.l` files are Alef; `.c` files are C. The front-end is the same; a flag (`cmode` inside the compiler) changes the handful of rules on which the languages genuinely disagree:

| Aspect | Alef (`.l`) | C (`.c`) |
|---|---|---|
| `float` | 64-bit (highest precision the hardware offers) | 32-bit IEEE single; `double` is 64-bit; `long double` is 80-bit x87 |
| Reserved words | Alef's keywords are reserved | Alef-only keywords (`alt`, `proc`, `task`, `par`, `become`, `rescue`, `alloc`, `unalloc`, `zerox`, `tuple`, `chan`, `private`, …) are ordinary identifiers |
| Tag names | one namespace shared by types and identifiers | struct/union/enum tags live in a namespace of their own |
| Function `f()` | `f(void)` | no parameter information |

These rules are detailed in Chapter 4. Their common motivation is that a program written in C must keep its C meaning when compiled by this toolchain, while an Alef program must keep its Alef meaning.

## 1.5 Self-hosting and bootstrap

The toolchain is built in two stages. The *first stage* is built by the system C compiler (`cc -std=c99 -pedantic`, with `bison` for the parser) and yields `build/alefc-bootstrap`. The *second stage* recompiles the compiler's own source with the first stage, links it with `alef-ld`, and yields `build/alefc`, a compiler built by itself (`make selfhost`, part of the default `make`). The second stage is required to pass the same test suites as the first (`make test-selfhost`). The only place the system `cc` is trusted is compiling the compiler's own source; once built, the toolchain does not call `gcc`, `clang` or binutils to compile a program with the native back-ends. The installed tools are the self-hosted ones.

Self-hosting is not decorative: compiling the compiler's own C source is itself a substantial conformance test, and it revealed defects such as identifier collisions between compiler variables and Alef reserved words (a C variable named `alt`, a union member named `byte`) which had to be renamed in the source so that Alef's own front-end could read it.

## 1.6 Repository organisation

```
alef/
├── alefc/            the driver (alefc)
├── alef-cc/          the compiler
│   ├── frontend/     lex.c, parl.y, tree.c, type*.c, decl.c, func.c, init.c, symtab.c, …
│   ├── middle/       ir.[ch], lower.c, verify.c  (the Alef IR, Chapter 4A)
│   ├── backend/      backend.[ch] + one directory per architecture
│   └── cemit.c       the C99 back-end
├── alef-as/          assembler (parser, encoder, asmlib)
├── alef-ld/          linker
├── target/           target resolution and data model (Target, TargetInfo)
├── isa/              tables/<arch>.tab, tab_runtime.h, isa_target.[ch]
├── objfmt/           obj6, elf32, elf64, dwarf
├── products/         product descriptors (<arch>-<platform>.mk)
├── machines/         board descriptors and memory maps for raw images
├── libalef/          the Alef libraries
│   ├── rt/           hosted runtime: libalef (chan, proc, task, alt), fmt, utf, bio
│   └── std/          the Alef standard library (.l sources)
├── runtime/          runtimes for bare-metal and CP/M targets
├── libc/             the toolchain's C library (sources.mk, src/, config/, platforms/)
├── include/          alef/ (Alef headers), compat/ (runtime C API), priv/, hostshim/
├── tools/            tab2c, cpm (Z80/CP-M emulator), test runners, checkers
├── samples/          one Alef program per language feature
├── tests/            unit, IR, native, C99, libm, link, object, bare, CPU, …
├── docs/             all documentation (en/, pt-BR/, reference/)
└── man/              the original Plan 9 manual pages
```

The front-end is a port of the original Plan 9 sources (twelve `.c`/`.y` files, today in `alef-cc/frontend/`: `lex.c`, `parl.y`, `tree.c`, `type.c`, `type2.c`, `type3.c`, `decl.c`, `func.c`, `init.c`, `pack.c`, `misc.c`, `mpatof.c`, plus the compiler's `main.c`), which were modernised to C99/POSIX and then extended very substantially, chiefly to accept real C. The middle-end, the back-ends, the assembler, the linker and the libraries were written for this project.

## 1.7 Building and running

```sh
make                      # build alefc, alef-cc, alef-as, alef-ld (stage 1)
make test                 # all unit, native, C99, libm, libc, link, object, bare tests
make selfhost             # stage 2: the compiler compiled by itself
alefc -o prog file.l      # compile + link + run one Alef program
alefc -o prog.c file.l    # emit the C99 intermediate form
alefc -6 -o prog file.c   # native code generation
```

Build requirements are `gcc` or `clang`, `bison`, `make` and `ar`. Nothing else is fetched at build time. `make`, `make selfhost` and `make install` never run tests as a side effect; only `make test*` does.

## 1.8 Provenance and licensing

The compiler and the language originate from the Plan 9 distribution; the compiler is ported from the preserved Plan 9 archive of Alef. The runtime support layer (formatted output with user-defined verbs, buffered I/O, UTF-8) is adapted from a stripped-down backport of the `lib9`/`libbio` libraries of plan9port (MIT licence, Plan 9 Foundation). The C library takes musl as its reference design. The *Alef User's Guide* by Bob Flandrena and the *Alef Language Reference Manual* by Phil Winterbottom are included in converted form under `docs/en/language/`.
