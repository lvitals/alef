# A tour of the repository

A compiler is a pipeline, and the source tree follows that pipeline. This
page walks through it in the order a program travels: from the command you
type, through the compiler, the assembler and the linker, to the libraries
linked into the result. Keep [Chapter 1 of the book](book/01-introduction.md)
open alongside — it shows the same pipeline as a diagram.

## 1. The journey of a program, folder by folder

```
 you type ──▶ alefc/            the driver: reads options, runs the stages
                │
                ▼
             alef-cc/           the compiler
               frontend/          lexer, parser, symbol tables, type checker
               middle/            the Alef IR: lowering and verification
               backend/<arch>/    instruction selection per architecture
               cemit.c            the C99 back-end (Alef → C)
                │       ▲
                │       └── target/   which machine? (Target, TargetInfo)
                │       └── isa/      what does the machine look like? (.tab tables)
                ▼
             alef-as/           the assembler, driven by isa/tables/*.tab
                │
                ▼
             objfmt/            object and executable formats (Obj6, ELF, DWARF)
                │
                ▼
             alef-ld/           the linker
                │
                ▼
   libraries linked into your program:
             libalef/rt/        runtime of hosted programs (Linux)
             libalef/std/       Alef standard library (written in Alef)
             runtime/           runtimes of the cross targets (CP/M, bare metal)
             libc/              alef/libc, the C library (musl as reference design)
```

## 2. Every top-level folder

| Folder | What it contains | Read with |
|---|---|---|
| `alefc/` | the **driver** (`main.c`): parses `gcc`-style options, resolves the target, runs `alef-cc`, `alef-as` and `alef-ld` | Appendix A |
| `alef-cc/` | the **compiler** proper | Chapters 3–7 |
| `alef-cc/frontend/` | lexer (`lex.c`), grammar (`parl.y`), declarations (`decl.c`), C symbol table (`symtab.c`), type checking (`type*.c`), trees (`tree.c`) | Chapters 3–4 |
| `alef-cc/middle/` | the **Alef IR** (`ir.h`), lowering from the AST (`lower.c`), verifier (`verify.c`) | Chapter 4A |
| `alef-cc/backend/` | one folder per architecture (`amd64`, `riscv64`, `z80`, `8080`, `z180`, `ez80`, `r800`, `z280`) and the registry `backend.c` | Chapters 5–7 |
| `target/` | the **target model**: `Target` = architecture + ABI + platform, its capabilities, and the data model `TargetInfo` (sizes and alignments of C types) | Chapter 5 |
| `isa/` | the **instruction-set layer**: the architecture tables `isa/tables/*.tab` and the code that queries them (`isa_target.c`, `roles.c`) | Chapter 8 |
| `alef-as/` | the **assembler**: parses assembly text and encodes it from the tables | Chapter 9 |
| `objfmt/` | **object formats**: Obj6 (the toolchain's own relocatable format), ELF32/ELF64 writers, DWARF debug information | Chapter 10 |
| `alef-ld/` | the **linker**: symbol resolution, archives, relocation, memory maps for raw images | Chapter 10 |
| `libalef/rt/` | runtime for **hosted** programs: Plan 9 compatibility on POSIX (`posix/`), formatted printing, UTF-8 and buffered I/O (`common/`), the concurrency runtime on threads (`posix/alef/`) | Chapter 11 |
| `libalef/std/` | the Alef **standard library**, written in Alef (`*.l`): regular expressions, `strtoi`, random numbers… | User's guide |
| `runtime/` | runtimes for the **cross targets**, by platform × architecture: `bare/<arch>` (software arithmetic), `cpm/<arch>` (CP/M console), `alef/` (portable concurrency on coroutines) | Chapters 11, 13 |
| `libc/` | **alef/libc**, the toolchain's own C library (musl as its reference design), organised by architecture (`arch/`, `config/`) and platform (`platforms/`) | Chapter 12 |
| `include/` | headers: `alef/` (the Alef library interface: `alef.h`, `bio.h`, `regexp.h`), `compat/` (Plan 9 headers for the C99 route), `hostshim/` (small host adapters) | — |
| `products/` | one `.mk` descriptor per **product** (`z80-cpm.mk`, `amd64-linux.mk`, …): what to build and install for it | [Targets and packaging](design/targets-and-packaging.md) |
| `machines/` | concrete machines: **board** descriptors (`*.board`, a product plus a memory map) and **memory maps** (`*.mem`, where ROM and RAM are) | [Bare metal](design/bare-metal.md) |
| `tools/` | programs used **by the build**, built with the host compiler: `tab2c` (compiles `.tab` tables), the CP/M emulator `cpm/`, the test runners `testrun/`, architecture checks | Chapter 14 |
| `tests/` | the test suites, one folder per kind (see [Testing](testing.md)) | Chapter 14 |
| `samples/` | one Alef program per language feature, with expected output | User's guide |
| `docs/` | this documentation | — |
| `man/` | manual pages in troff: `man/1/alefc` for the driver (installed as `alefc(1)`), and the original Plan 9 pages of Alef and its libraries (`man/1`, `man/2`, `man/4`) | [Using alefc](using-alefc.md) |
| `build/` | everything the build produces (not part of the source) | — |

## 3. Words that look alike

Some names in a compiler project are easy to confuse. This glossary fixes
their meaning in this tree.

| Word | Meaning here | Where |
|---|---|---|
| **architecture** (arch) | an instruction set: `x86_64`, `riscv64`, `z80` | `isa/tables/`, `alef-cc/backend/` |
| **ISA table** | the description of one architecture's instructions, registers and relocations | `isa/tables/<arch>.tab` |
| **ABI** | the calling convention and data layout rules on an architecture | `target/` |
| **platform** | what the program runs on: Linux, CP/M, or nothing (bare) | `target/`, `runtime/`, `libc/platforms/` |
| **target** | the triple *architecture + ABI + platform*, with its capabilities; what the compiler generates code for | `target/` |
| **product** | a *named, buildable* target (`z80-cpm`): which libraries to build and install for it | `products/*.mk` |
| **board** | a concrete machine: a product plus a memory layout | `machines/*.board` |
| **layout** | a memory map of ROM and RAM regions | `machines/*.mem` |
| **runtime** | code linked into *your* program to support the language | `libalef/rt/` (hosted), `runtime/` (cross) |
| **standard library** | ordinary library functions | `libalef/std/` (Alef), `libc/` (C) |
| **object format** | the file format of compiled code | `objfmt/` |

Short version: *isa* describes a CPU, *target* combines it with an ABI and a
platform, *product* makes a target buildable, *board* places a product on a
real machine.

## 4. Where to look when you want to …

| … | look at |
|---|---|
| see how a keyword is recognised | `alef-cc/frontend/lex.c` |
| change the grammar | `alef-cc/frontend/parl.y` |
| understand a type error | `alef-cc/frontend/type.c`, `type2.c`, `type3.c` |
| follow a construct from AST to IR | `alef-cc/middle/lower.c` |
| see how an IR operation becomes amd64 code | `alef-cc/backend/amd64/select.c` |
| add or fix an instruction encoding | `isa/tables/<arch>.tab` |
| understand a link error | `alef-ld/link.c` |
| add a target | Chapter 7.3 of the book, `products/`, `target/target.c` |
| add a C library function for a platform | `libc/` (Chapter 12) |

## 5. Names that changed

If you read older material (commit messages, mailing-list posts, the
archived development records), you will meet the earlier names. They were
changed so that each name says what the folder is:

| Old name | New name | Why |
|---|---|---|
| `targets/` | `products/` | it held *product* descriptors, and `targets/` next to `target/` was confusing |
| `libc/targets/` | `libc/config/` | per-architecture *configuration* of the C library |
| `isa/target.{c,h}` | `isa/isa_target.{c,h}` | it is the ISA view of a target, distinct from `target/target.c` |
| `fmt/` | `objfmt/` | *object* formats, not text formatting (`fmt` is also Plan 9's `print` library) |
| `tools/alefc/` | `alefc/` | the driver is a product of the toolchain, not a build tool |
| `alef-cc/runtime/`, then `libalefrt/` | `libalef/rt/` | the Alef libraries live together under `libalef/`; `rt` builds `libalefrt` |
| `alef-cc/lib/`, then `libalefstd/` | `libalef/std/` | `std` builds `libalefstd` |
| `doc/`, `docs/` | `docs/en/`, `docs/pt-BR/` | one documentation tree, one folder per language |
