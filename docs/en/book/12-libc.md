# Chapter 12. The C library and the platform model

A compiler that claims to replace `gcc` must be able to link programs against a C library, and a compiler that claims to target a machine with no operating system must be able to supply one. This chapter describes the library that accompanies the toolchain, `alef/libc`; the three ways a program may obtain its C library; and the layering that lets one body of sources serve every processor — from a 16-bit Z80 to a 64-bit x86 — and every environment, from a Linux process to a ROM with no operating system at all.

`alef/libc` takes [musl](https://musl.libc.org/) as its reference design. Its directory layout, its header organisation and, above all, its separation between a portable core and the code that needs an operating system follow musl's. Readers who know musl will recognise the shape; readers who do not will find in this chapter what that shape is for.

## 12.1 Three ways to get a C library

A C program compiled by `alefc` can use one of three libraries. The toolchain supports all three, because each answers a different need:

| Mode | When to use it | Headers | Link |
|---|---|---|---|
| **glibc, hosted** | a program for the Linux host — the default | the system's own headers | dynamic, through the host's loader |
| **musl, hosted** | a Linux host with musl installed (for example `/usr/lib/musl`) | `ALEF_SYSINC=/usr/lib/musl/include` | against musl |
| **`alef/libc`** | any other target: static Linux programs, CP/M, bare metal | the target's own headers | static, by `alef-ld` |

One rule governs the choice: **the headers and the library must belong to the same mode.** Compiling against glibc's `<stdio.h>` and linking with `alef/libc` produces a program whose `FILE` has one layout in the caller and another in the library. There is therefore no project-local stand-in for system headers.

For a cross product the driver applies the rule by itself: `alefc --target=z80-cpm prog.c` compiles against the headers staged for `z80-cpm` (`lib/alef/targets/z80-cpm/include` once installed) and forbids the preprocessor from ever falling back to the host's `/usr/include`.

## 12.2 Three principles

`alef/libc` is not "the amd64 libc" nor "the Linux libc". One set of sources serves every architecture and every environment, and three principles make that possible.

**Architecture agnosticism.** The algorithms — `strlen`, `memcpy`, the `printf` family — encode no pointer width, no byte order and no instruction. What differs between processors is *described*, not *programmed*: a new architecture adds a configuration file, `libc/config/<arch>.mk`, and a directory of CPU-specific headers, `libc/arch/<arch>/`. No algorithm is copied per CPU.

**Platform agnosticism.** Nothing in the portable sources calls `write(2)`, a CP/M BDOS function or a RISC-V `ecall`. Console, termination, heap and start-up belong to the *platform*, and the library reaches them through a few named hooks (Section 12.5).

**Every data model from 16 to 64 bits.** Each configuration declares the widths of pointers, `size_t`, `ptrdiff_t`, `short`, `int` and `long`:

```make
# libc/config/z80.mk                  # libc/config/x86_64.mk
LIBC_POINTER_BITS := 16               LIBC_POINTER_BITS := 64
LIBC_SIZE_BITS    := 16               LIBC_SIZE_BITS    := 64
LIBC_PTRDIFF_BITS := 16               LIBC_PTRDIFF_BITS := 64
LIBC_LONG_BITS    := 32               LIBC_LONG_BITS    := 64
LIBC_INT_BITS     := 16               LIBC_INT_BITS     := 32
LIBC_SHORT_BITS   := 16               LIBC_SHORT_BITS   := 16
```

The library's `Makefile` checks the declaration before compiling anything. Every width must be 8, 16, 32 or 64; a byte is always 8 bits; `size_t` and `ptrdiff_t` must be as wide as a pointer, because they must be able to describe any object and any difference of addresses. Notice that the width of the *registers* does not appear: the Z80 is an 8-bit processor with 16-bit pointers, and its C data model is what the table says. Code admitted to the library must be correct under every such model, so it uses `size_t` and `uintptr_t`, never a literal width.

A fourth, smaller rule keeps the tree tidy: no file name in `libc/` begins with `_` (an internal `__cos.c` is named `cos_internal.c`), and assembly sources that need the C preprocessor end in `.sx` rather than `.S`. The names say what the files are without relying on conventions of another project's tree.

## 12.3 The layout

```
libc/
  Makefile               one builder for every combination: ARCH= and PLATFORM=
  sources.mk             which sources form each part of the library (12.4)
  src/                   the sources, grouped by subject (stdio/, string/, math/, thread/ …)
  include/               the public headers
  config/<arch>.mk       data model and code-generation flags — never selects an OS
  arch/generic/, arch/<arch>/
                         CPU-specific headers: bits/alltypes.h.in, atomics,
                         system-call conventions
  platforms/bare.mk      no operating system
  platforms/cpm.mk       CP/M
  platforms/unix.mk      Linux: the POSIX layer and crt1
  platforms/noos/        what a platform without an OS needs: exit, stdio's
                         three streams, CP/M files, empty system-call stubs
  platforms/unix/crt1.s  the process entry point on Linux
  tools/mkalltypes.sed   generates bits/alltypes.h for each architecture
  VERSION                the library's version
```

The configurations that exist today are `x86_64`, `riscv64` and `z80` (the whole Z80 family shares the `z80` data model; a member selects its own instruction set with `LIBC_MARCH`, for example `ARCH=z80 LIBC_MARCH=8080`).

`ARCH` and `PLATFORM` are **independent axes**. A Z80 is not CP/M: `z80-cpm` and `z80-bare` are two combinations of the same architecture, just as `x86_64-unix` and `x86_64-bare` are. Keeping the axes apart is what prevents the CP/M console from leaking into a ROM image, or Linux system calls into a CP/M program.

Some headers are *generated* for each target rather than written by hand. `bits/alltypes.h`, which defines `size_t`, `intptr_t`, `wchar_t` and their relatives, is produced from `arch/<arch>/bits/alltypes.h.in` by `tools/mkalltypes.sed`, so the type definitions always agree with the data model of Section 12.2.

## 12.4 Three source sets, three archives

`sources.mk` divides the sources into sets according to **what they require from the environment**. This division is the heart of the design.

| Set | Size | Requires | Built for |
|---|---|---|---|
| `LIBC_CORE_SOURCES` — the **portable core** | 16 files (string and memory functions, number conversion) | nothing at all | every platform |
| `LIBC_NOOS_SOURCES` — **C99 without an OS** | 304 files, plus `platforms/noos/` | the platform's console, exit and heap hooks | CP/M, and bare metal where the architecture's runtime provides the hooks |
| `LIBC_UNIX_SOURCES` — **the POSIX layer** | 1310 C files and 28 assembly files | a Unix kernel | Linux |

The core is small on purpose: a file enters it only when it has been shown to compile and behave correctly under every data model, and it must call nothing outside itself. The no-OS set completes ISO C99 — stdio, `ctype`, locale, wide characters, the environment, random numbers, `exit` — on top of the platform hooks. The POSIX layer is everything that needs a kernel: files and processes, sockets, signals, threads, time zones, the full mathematics and complex-number libraries, and the `mallocng` allocator (`src/malloc/mallocng/`).

The sets become archives as follows:

| Product | `libc.a` | Platform archive | Start-up |
|---|---|---|---|
| `x86_64-unix` | the core (16 objects) | `libposix.a` (1338 objects) | `crt1.o` |
| `z80-cpm` | core + no-OS set (330 objects) | the CP/M runtime `libcpm-z80.a` (Chapter 13) | from the runtime |
| `z80-bare` | core + no-OS set (329 objects) | none | from the runtime |

On Linux, the two archives have **disjoint members**: `libc.a` is the portable core and nothing more, and a test verifies that a bare program links without `libposix.a` and that no object appears in both archives. A hosted program built against `alef/libc` links exactly three pieces:

```sh
alefc -6 -static -e _start -nostdlib crt1.o prog.c libc.a libposix.a
```

(`alefc -static` writes this line for you; it is shown here to make the parts visible.)

**Linking only what is used.** On a 16-bit machine every byte counts, so the Z80 configuration builds stdio *on demand* (`-D__ALEF_STDIO_ON_DEMAND`). The floating-point half of `printf` is linked only if the program passes a floating-point value to a variadic function — the Z80 code generator then refers to the symbol `__libc_fltused` — and the floating-point half of `scanf` only if it passes a pointer to one (`__libc_fltscan`). A program that prints only integers does not carry a floating-point formatter.

## 12.5 The platform hooks

A platform without an operating system must still let `printf` print and `exit` end the program. `alef/libc` asks it for very little:

| Need | Hook | Who provides it |
|---|---|---|
| end the program | `__alef_exit(status)` | the platform files of the Alef runtime (`runtime/alef/<cpu>/`) |
| write and read characters | `__alef_putc(c)`, `__alef_getc()` — `stdout`, `stderr` and `stdin` are built on them (`platforms/noos/stdio.c`) | the same platform files |
| allocate memory | `malloc`, `free` over a region given by `__alef_heapinit(base, limit)` | the heap of the Alef runtime (`runtime/alef/heap.c`) |
| open files (CP/M only) | `fopen` over CP/M file control blocks | `platforms/noos/cpmfile.c` |

These are the same hooks the Alef concurrency runtime needs (`runtime/alef/rt.h`), so a platform written once serves both the C library and Alef's processes and channels.

`exit` shows how the layers meet. The library's part is portable:

```c
/* libc/platforms/noos/exit.c */
_Noreturn void exit(int code)
{
	__funcs_on_exit();     /* the functions registered with atexit */
	__stdio_exit();        /* flush the streams */
	_Exit(code);
}

_Noreturn void _Exit(int code)
{
	__alef_exit(code);     /* the platform takes over */
	for (;;);
}
```

and only `__alef_exit` differs between machines: on CP/M it returns to the operating system, on a bare Z80 it leaves the status in `HL` and executes `HALT`. The functions registered with `atexit` and the stdio flush are *weak* symbols: a program that never calls `atexit` or uses stdio does not pay for them.

On Linux the hooks are the kernel itself. `crt1.s` provides `_start`, which calls `__libc_start_main`; that function sets up the thread pointer and thread-local storage, initialises stdio and `environ`, gives each thread its own `errno`, runs `main`, and makes `exit` flush the streams. Threads are created with the kernel's `clone`. Start-up and exit walk the `.init_array` and `.fini_array` sections, whose bounds the linker synthesises (Chapter 10). The x86-64 library is compiled with `-fPIE`, so the same `libc.a` serves fixed-address, PIE and static-PIE programs.

## 12.6 Mathematics and `long double`

On Linux the complete mathematics library — `float`, `double` and `long double` versions of every function — and the complex-number library are part of `libposix.a`, and the tests run them **against reference values**, not merely compile them. On x86-64 `long double` is the 80-bit x87 type of the System V ABI, so values pass unchanged between code compiled by `alefc` and code compiled by `gcc`.

On the no-OS platforms the library contains only the mathematical helpers that formatted input and output need (`frexpl`, `scalbn`, `fmodl` and a few others). Floating-point arithmetic itself on processors without a floating-point unit, such as the Z80, comes from the software-arithmetic runtime of Chapter 13.

A difference between the two languages deserves a note: in C, `float` is the 32-bit IEEE type; in Alef, `float` remains 64-bit, as the language manual defines it. The front-end knows which language it is compiling and chooses accordingly.

## 12.7 A demanding test of the compiler

Apart from the compiler's own source, the C library is the largest and most demanding C program the toolchain compiles, and it is compiled entirely by `alefc` itself, for every target. It exercised, among other features: weak symbols and aliases, and `typeof`; bit-fields; variable-length arrays; `case` labels inside nested statements (Duff's device); incomplete structures completed later; `_Complex`; compound literals of every kind, including `&(T[N]){…}`; designated initialisers of arbitrary depth; `va_arg` of `long double` and of unions; structures passed and returned by value; `long double` arithmetic; and inline assembly for atomics, system calls and the thread pointer. The rule applied whenever a source could not be compiled was that **the compiler is fixed, not the library**: working around a gap in the library would only hide it from the next program.

## 12.8 Building, installing and testing

The top-level build compiles the library for every selected product (for example `build/libc/z80-cpm/`) and stages each cross product's headers in `build/targets/<product>/include`; `make install` copies them to `lib/alef/targets/<product>/`. The library can also be built by hand:

```sh
make -C libc ARCH=x86_64 PLATFORM=unix
make -C libc ARCH=z80 PLATFORM=cpm
make -C libc ARCH=z80 PLATFORM=bare LIBC_MARCH=8080
```

A sysroot for static Linux programs is installed with `make install-alef-libc DESTDIR=… PREFIX=/usr`. Its shape is:

```
$(PREFIX)/lib/alef/
  include/           the C99 headers; bits/alltypes.h for the target;
                     sys/, arpa/, netinet/ … only for the Unix platform
  include/alef/      the Alef language headers (alef.h)
  lib/libc.a         the portable core
  lib/libposix.a     the POSIX layer (Unix only)
  lib/crt1.o         the entry point (Unix only)
```

The library is tested at several levels:

| Target | What it checks |
|---|---|
| `make test-alef-libc` | stages a sysroot and links and runs static programs against it, with no host library |
| `make test-libposix` | the separation of `libc.a` and `libposix.a`, and a running program that uses `malloc`, `printf`, an error return (`close(-1)` giving `EBADF`) and a thread with its own `errno` |
| `make test-libm` | the mathematics and complex functions against reference values |
| `make test-libc-c` | C language features through the library: `_Complex`, `long double`, `__int128`, `<stdatomic.h>`, `<tgmath.h>`, thread-local storage, `ucontext` |
| `make test-libc-asm` | the library's assembly sources through `alef-as` |
| `make test-z80-native` | the library on the Z80 family, under the CP/M emulator |

## 12.9 What is not provided

Dynamic loading is not part of `alef/libc`: in a static program `dlopen` reports "Dynamic loading not supported". Providing it would require a dynamic loader in the library; programs that need shared libraries use the hosted glibc mode instead (Section 12.1).

The RISC-V configuration (`config/riscv64.mk`, `arch/riscv64/`) describes the LP64 data model and the Linux system-call conventions, but the RISC-V products do not yet link a RISC-V build of `alef/libc`: their programs use the Alef runtime (`libalef-riscv64.a`) and their own code. Completing that build is future work (see [Project status](../project-status.md#4-future-work)).

## 12.10 Building external programs

An external program brings its own build system; the toolchain's role is to be the compiler in it. The driver therefore behaves like any C compiler driver — `-I`, `-D`, `-c`, `-o`, `-static`, `-e`, dependency files — so that a program's `Makefile`, `configure` script or CMake project works when `CC=alefc`. Programs built this way can use either hosted mode, or `alef/libc` for a fully static binary. [Using `alefc`](../using-alefc.md) shows how with the common build systems.

## Exercises

1. Read `libc/config/z80.mk` and `libc/config/x86_64.mk`. Write the `config/<arch>.mk` for a hypothetical processor with 32-bit pointers and 16-bit `int`. Which check in `libc/Makefile` would reject `LIBC_SIZE_BITS := 16` for it, and why is that check correct?
2. Compile a program that prints only an integer, and one that prints a `double`, both with `alefc --target=z80-cpm`. Compare the sizes of the two `.COM` files and explain the difference using Section 12.4.
3. Why must the portable core call nothing outside itself? Find one function in the no-OS set that could not be in the core, and name the hook it depends on.
4. On Linux, link a program with `libc.a` and `libposix.a` explicitly (Section 12.4). Then remove `libposix.a` from the command: which symbols are undefined, and which source set do they come from?
