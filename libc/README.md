# `alef/libc` — the C library for cross and bare-metal targets

`alef/libc` is the toolchain's own C99 library (version in `VERSION`),
with [musl](https://musl.libc.org/) as its reference design. It is
**independent of the operating system** and works on machines whose
pointers are 16, 32 or 64 bits wide. It is the subject of
[Chapter 12 of the book](../docs/en/book/12-libc.md).

## Where it fits

A program compiled by `alefc` can use one of three C libraries:

| Mode | Library | Used for |
|---|---|---|
| hosted, glibc | the system's glibc | ordinary Linux programs (the default) |
| hosted, musl | the system's musl | Linux systems based on musl |
| **`alef/libc`** | **this tree** | static programs, cross targets (Z80 family, RISC-V), bare metal |

## Two independent axes: architecture and platform

The central design idea is that *what the CPU is* and *what the program
runs on* are independent choices:

* **`ARCH`** selects the data model, the ABI and the CPU primitives:
  `x86_64`, `riscv64`, `z80`. Files: `config/<arch>.mk` (type widths) and
  `arch/<arch>/` (CPU-specific headers and code); `arch/generic/` holds the
  defaults.
* **`PLATFORM`** selects the services of the environment — startup,
  console, files, clock, heap, exit: `bare` (nothing; the application or
  board provides hooks), `cpm` (BDOS calls) or `unix` (system calls and the
  POSIX extension). Files: `platforms/<platform>.mk` and
  `platforms/<platform>/`.

So `z80-bare` and `z80-cpm` share types, ABI and every algorithm, and
differ only in startup and I/O. Neither axis ever creates a second copy of
`strlen` or `memcpy`.

```
your program
   │
   ├── libposix.a / libcpm.a     the operating system's API (optional)
   │          │
   └──────── libc.a              portable C99
                 │
          arch/<arch>  +  platform runtime
```

## The data-model contract

Every `config/<arch>.mk` sets the widths of pointers (`size_t`,
`ptrdiff_t`), `short`, `int` and `long` to one of **8, 16, 32 or 64** bits;
`CHAR_BIT` is always 8. The Makefile rejects anything else.

| Example | pointer | `int` | `long` |
|---|---|---|---|
| Z80 family / CP/M | 16 | 16 | 32 |
| ILP32 | 32 | 32 | 32 |
| LP64 (`x86_64`, `riscv64`) | 64 | 32 | 64 |

Portable sources must be correct under every model: they iterate with
`size_t` and never assume 8-byte words or a 32-bit `int`. Word-at-a-time
techniques that scale with `sizeof(size_t)` are fine; per-architecture
`#ifdef` forks in the portable sources are not.

## Layout of this folder

| Path | Contents |
|---|---|
| `sources.mk` | the portable C sources admitted into `libc.a`: no system calls, no BDOS, no file descriptors |
| `src/`, `include/` | the algorithms and the public headers |
| `config/<arch>.mk` | data-model widths per architecture |
| `arch/<arch>/`, `arch/generic/` | CPU and ABI specifics |
| `platforms/<platform>.mk`, `platforms/<platform>/` | environment services (`noos/` is shared by the platforms without an OS) |
| `tools/` | helpers used by the build |
| `Makefile` | one builder for every architecture and platform |

## Building and installing

```sh
make -C libc ARCH=x86_64 PLATFORM=bare
make -C libc ARCH=z80 PLATFORM=cpm

# a sysroot for static hosted programs (from the top-level Makefile)
make install-alef-libc DESTDIR=/tmp/stage PREFIX=/usr

# only the headers of one architecture
make -C libc ARCH=z80 ALEFC=$PWD/build/alefc PREFIX=/usr DESTDIR=$HOME/z80-sysroot install-headers
```

The installed sysroot has the shape of a musl installation:

```
$(PREFIX)/lib/alef/
  include/           stdio.h, string.h, …
  include/bits/      alltypes.h and architecture bits
  include/sys/ …     only with PLATFORM=unix (arpa/, netinet/, …)
  include/alef/      the Alef language headers (alef.h)
  lib/libc.a         C99
  lib/libposix.a     the POSIX extension (PLATFORM=unix)
```

When compiling against this library, use only its headers: set
`ALEF_SYSINC` to its `include/` and `ALEF_NOSTDINC=1` so that the host's
`/usr/include` is never consulted. For the cross products this is
automatic: the top-level build stages each product's headers in
`build/targets/<product>/include` (installed as
`lib/alef/targets/<product>/include`), and `alefc --target=<product>` uses
them by itself.

## Run-time environment

A program linked with `alef/libc` reads one variable of its own:

| Variable | Meaning |
|---|---|
| `ALEF_LOCPATH` | a colon-separated list of directories searched for the locale files named by `setlocale` (for example `LC_ALL=pt_BR.UTF-8`). It is ignored by set-user-ID programs. Without it, only the built-in `C` and `C.UTF-8` locales exist. |

## Tests

```sh
make test-alef-libc     # stage a sysroot and link programs against it
make test-libm          # the math library against reference values
make test-libposix      # the POSIX layer, threads and startup
make test-libc-asm      # the assembly sources of the library
```

`libc/` is self-contained and maintained in this repository; it never
needs an installed musl.
