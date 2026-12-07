# Targets, products and packaging

This document explains **how one source tree becomes a toolchain for many
machines**: the vocabulary (arch, ABI, platform, target, product, board), where
each piece lives, how a build selects what goes into the binaries, and what the
installed sysroot looks like. It replaces two earlier working documents
(*Architecture layout* and *Targets, bare metal, features and packaging*),
whose plans are now implemented.

Read it after Chapter 5 of the book (*Back-end architecture and the
retargeting boundary*).

## 1. Vocabulary

Compiler people use "target" for several different things. This project
gives each one its own name, and the code uses the same names
(`target/target.h`):

| Term | Meaning | Example | Where it lives |
|---|---|---|---|
| **Host** | The machine where the *compiler runs*. It does not decide what code is produced. | `x86_64-linux` | — |
| **Arch** | An instruction set (ISA). One table and one back-end each. | `z80`, `amd64`, `riscv64` | `isa/tables/<arch>.tab`, `alef-cc/backend/<arch>/` |
| **ABI** | Calling convention and data model of an arch. Selects the `TargetInfo`. | SysV x86-64, RISC-V LP64, Alef Z80 | `target/target.c`, `target/target_info.c` |
| **Platform** | The environment the generated program runs in. | `linux`, `cpm`, `bare` | `runtime/<platform>/`, `libc/platforms/` |
| **Target** | A resolved combination Arch + ABI + Platform, with named *capabilities*. | the `Target` for Z80 + CP/M | `target/target.c` |
| **Product** | The user-facing *name* of a target, used on the command line and in builds. | `z80-cpm`, `z80-bare`, `amd64-linux` | `products/<product>.mk`, `products[]` in `target/target.c` |
| **Format** | Object or image format a product produces. | `obj6`, `elf64`, `rawbin`, `com` | `objfmt/` |
| **Feature** | A toolchain capability a product needs, explicit or derived from its formats. | `cpm_rt`, `freestanding`, `dynlink`, `dwarf` | `products/*.mk` |
| **Board** | A concrete machine under a bare target: a product plus a memory layout. *Not* a back-end. | `z80-romram` | `machines/<name>.board` |
| **Layout** | A memory map for raw images (`alef-ld --script=`). | `z80-romram.mem` | `machines/*.mem` |
| **Profile** | A product line of the toolchain itself (not a target). Only `host` exists. | `ALEF_PROFILE=host` | `Makefile` |

Rules that follow from the table:

* arch ≠ target, target ≠ profile, platform ≠ format, `bare` is not an
  architecture;
* `z80` does **not** imply "Z80 + CP/M": the same Z80 back-end serves
  `z80-cpm` and `z80-bare`;
* spelling aliases exist for historical reasons: the product prefix `amd64`
  and the ISA name `x86_64` (`-march=x86_64`, `isa/tables/x86_64.tab`) name
  the same arch.

> **Teaching note.** When students say "the target", ask them *which one*:
> the ISA? the operating system? the name they typed after `--target=`? Most
> confusion in cross-compilation comes from mixing these levels.

## 2. The principle

> Adding an architecture or a platform grows the set the *project* can build
> and, optionally, the *installed package*; it must **not** make every
> toolchain binary larger.

One source tree produces toolchains with different sets of products. There are
no plug-ins and no `dlopen`: the selection happens at link and install time.

```text
HOST
│ runs
▼
alefc ──► alef-cc, alef-as, alef-ld
          │ generate for
          ▼
TARGET = ARCH + ABI + PLATFORM
          + FORMATS + FEATURES + RUNTIME
```

Examples (`alefc --print-target-info <product>` prints the real record):

```text
z80-cpm        arch z80,     platform cpm,   formats obj6 + com/raw,  runtime cpm
z80-bare       arch z80,     platform bare,  formats obj6 + raw,      runtime freestanding
amd64-linux    arch amd64,   platform linux, formats obj6 + elf64,    runtime posix
riscv64-bare   arch riscv64, platform bare,  formats obj6 + raw,      runtime freestanding
```

## 3. Anatomy of a product descriptor

Each product is one small make fragment under `products/`. For example
`products/z80-bare.mk`:

```make
ALEF_SELECT_TARGETS += z80-bare
ALEF_SELECT_ARCHES += 8080 z80
ALEF_SELECT_TABS += z80
ALEF_SELECT_FORMATS += obj6 rawbin
ALEF_SELECT_FEATURES += freestanding
ALEF_SELECT_RUNTIMES += rtsoft-z80.a
ALEF_SELECT_ARCH_DEFS += -DALEF_ARCH_Z80
```

* `ARCHES` — back-end directories compiled into `alef-cc` (the Z80 back-end
  is built on the 8080 selector, so both are listed);
* `TABS` — ISA tables compiled into `alef-as`/`alef-ld`;
* `FORMATS`/`FEATURES` — what the linker and runtime must support;
* `RUNTIMES` — archives installed in the product's sysroot;
* `ARCH_DEFS` — the `ALEF_ARCH_*` macros that `alef-cc/backend/backend.c`
  tests to register a back-end.

The build takes the union of the selected products:

```sh
make                                   # ALEF_TARGETS=all (default)
make ALEF_TARGETS=z80-cpm              # only what z80-cpm needs
make ALEF_TARGETS=z80-cpm,z80-bare
make ALEF_TARGETS=amd64-linux,riscv64-linux
make ALEF_TARGETS=z80-bare print-archobjs   # show what would be linked
```

Gates make sure the filter is real and not cosmetic: `make test-size-gates`
checks that a slim build does not contain the objects of unselected arches,
`make test-target-matrix` and `make test-install-filter` check combinations
and the installed tree.

## 4. Where the multi-architecture code lives

```text
alef-cc/
  frontend/                shared by every target (never names an arch)
  middle/                  Alef IR: shared by every target
  backend/backend.[ch]     the Backend contract and the registry
  backend/<arch>/          instruction selection, ABI, register model
target/                    Target resolution (Arch/ABI/Platform) + TargetInfo
isa/
  tables/<arch>.tab        registers, ABI lists, relocations, instructions
  isa_target.[ch]          query layer over the generated tables
alef-as/                   one generic, table-driven encoder
alef-ld/                   one generic linker (merge, symbols, relocations)
objfmt/                    Obj6, ELF32/ELF64, DWARF — by *format*, never by CPU
products/                  one descriptor per product
machines/                  boards and memory maps for raw images
runtime/                   runtimes linked into *target* programs:
  bare/<arch>/               soft arithmetic, soft float, scratch (no OS)
  cpm/<arch>/                CP/M BDOS and console (never in a bare package)
  alef/<arch>/               portable libalef (proc/task/chan) for coroutine targets
libalef/                   the Alef libraries
  rt/                        the *hosted* runtime (POSIX): libalef + fmt/utf/bio
  std/                       the Alef standard library (written in Alef)
libc/
  sources.mk, src/, include/   portable C99 algorithms (musl as reference design)
  config/<arch>.mk             data model / ABI widths — never selects an OS
  arch/<arch>/                 CPU-specific headers and primitives
  platforms/<platform>/        startup, console, files, heap, exit
```

External acceptance tests for each architecture live outside the repository
(a sibling `alef-arch-tests/<arch>/`), so that `make test` never requires
real hardware.

## 5. The C library: three compatible modes

`alefc` must work with **all three**; none replaces the others.

| Mode | When | Headers | Link |
|---|---|---|---|
| **glibc** (hosted) | Linux host, the default for development and `make test` | the real system headers (`ALEF_SYSINC`) | host loader + glibc |
| **musl** (hosted) | Linux host with musl installed | `ALEF_SYSINC=/usr/lib/musl/include` | musl static/shared |
| **`alef/libc`** (cross / freestanding) | `-static`, any arch, `PLATFORM=bare`, `cpm`, `unix` | the sysroot's C99 headers | `alef-ld`, static |

There is **no project-local stand-in for system headers**: a failure to parse
real glibc or musl headers is a front-end bug to fix, never a reason to ship a
substitute.

`alef/libc` is agnostic of architecture *and* of operating system:

* the algorithms in `sources.mk` encode no pointer width, endianness or
  opcode; a new arch adds `libc/config/<arch>.mk` (and, only if needed,
  CPU primitives), never a copy of `strlen`;
* nothing in `sources.mk` calls `write(2)`, BDOS or `ecall`; I/O, heap, exit and
  `crt0` live in `libc/platforms/<platform>/`;
* every `config/<arch>.mk` declares pointer/`size_t`/`ptrdiff_t`, `short`,
  `int` and `long` widths in **{8, 16, 32, 64}**, with `CHAR_BIT = 8`; the
  libc `Makefile` refuses anything else. ISA width ≠ data model: a Z80 is an
  8-bit CPU with 16-bit pointers.

```sh
make -C libc ARCH=x86_64 PLATFORM=bare
make -C libc ARCH=z80 PLATFORM=cpm
make install-alef-libc LIBCARCH=x86_64 LIBCPLATFORM=bare PREFIX=/usr
make test-alef-libc
```

## 6. The installed toolchain

`make install` installs the self-hosted tools and one sysroot per selected
product (`DESTDIR` and `PREFIX` work as usual):

```text
$(PREFIX)/bin/{alefc,alef-cc,alef-as,alef-ld}
$(PREFIX)/bin/libalefrt.so                    # only for *-linux (dynamic linking)
$(PREFIX)/lib/alef/toolchain.conf             # manifest: profile=…, targets=…
$(PREFIX)/lib/alef/targets/<product>/lib/     # per-product runtimes (bare ≠ cpm)
$(PREFIX)/lib/alef/{boards,layouts,include}/
$(PREFIX)/lib/alef/include/alef/              # Alef language headers (ALEFINC)
$(PREFIX)/lib/alef/lib/libc.a                 # alef/libc
```

The driver reads `toolchain.conf` instead of guessing what is installed:
`alefc --print-targets` lists exactly the installed products.

> The *installed* directory is still called `targets/<product>/` for
> compatibility with existing sysroots; in the *source tree* the descriptors
> live in `products/`.

## 7. Rules

1. `isa/tables/<arch>.tab` is the single source of truth for word width,
   alignment, registers, ABI register lists and relocations. Other modules
   query it through `IsaTarget`; nobody keeps a second equivalent table.
2. `alef-as` gets no `encode_<arch>.c` if the difference can be described in
   the table. Architecture-specific encoder code is acceptable only when a new
   encoding *shape* proves the table language cannot express it.
3. `alef-ld` gets no per-architecture linker. Only relocation application and
   final image details that are genuinely specific stay separate.
4. `objfmt/` is organised by format (`obj6`, `elf32`, `elf64`, raw), never by
   ISA.
5. `alef-cc/backend/<arch>/` contains back-end code only: no parser or type
   checker is ever copied. The only core file that names an arch is the
   registry `alef-cc/backend/backend.c`; the product table in
   `target/target.c` names products.
6. Shared modules never test `arch == X`; they consult the target's
   *capabilities* (`concurrency_runtime`, `elf`, `raw_binary`, `hosted`,
   `freestanding`, `position_independent`, `dynamic_link`, …).
7. Discovery of products, boards and layouts is done in C or in make
   fragments — never with `sed`/`awk`/shell generators — so that the
   self-hosted build (`alefc -6` compiling the toolchain) keeps working.

## 8. Checklist: adding a new architecture

1. `isa/tables/<arch>.tab` (Chapter 8) — `tab2c` validates it at build time.
2. `alef-cc/backend/<arch>/` defining one `const Backend` that generates from
   the Alef IR (Chapter 4A).
3. One line in `alef-cc/backend/backend.c` under `#ifdef ALEF_ARCH_<ARCH>`.
4. The Arch, ABI, Platform and product entries in `target/target.c`
   (and a `TargetInfo` in `target/target_info.c` if no data model fits).
5. `products/<arch>-<platform>.mk` for each product.
6. Optional: `runtime/bare|cpm/<arch>/` helpers, `libc/config/<arch>.mk`,
   boards and layouts.
7. Tests: assembler encodings (`tests/cpus/<cpu>/` style), the native suite
   under an emulator, and external acceptance tests.

The Makefile derives the object lists from the selected arches
(`ALEF_RESOLVED_ARCHES`): there is no hard-coded list of CPUs to edit.

## 9. Non-goals

* plug-ins or `dlopen` of back-ends;
* profiles other than `host`;
* silently changing the default `ALEF_TARGETS=all` to "only the host arch".

## See also

* [Bare-metal builds](bare-metal.md) — `-ffreestanding`, boards, memory maps.
* [The Z80 family](z80-family-cpus.md) — six processors, one back-end family.
* Book, [Chapter 5](../book/05-backend-architecture.md) and
  [Chapter 12](../book/12-libc.md).
