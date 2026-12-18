# Getting started

This guide takes you from a fresh checkout to compiling programs for three
very different machines: your Linux PC, a RISC-V board and a 1980s Z80
computer running CP/M. Every command below was run on the current tree; the
output shown is real.

## 1. What you need

| Tool | Why |
|---|---|
| a C99 compiler (`gcc` or `clang`) | to build the bootstrap compiler; afterwards the toolchain rebuilds itself |
| GNU `make` | the whole build is one `Makefile` |
| `bison` | generates the parser from `alef-cc/frontend/parl.y` |
| Linux on x86-64 | the hosted platform of the native back-end |
| *optional* `qemu-riscv64` | runs the RISC-V test suite (skipped without it) |
| *optional* `valgrind`, `gcov` | `make valgrind`, `make coverage` |

No assembler or linker from the system is used to produce Alef binaries:
the toolchain brings its own (`alef-as`, `alef-ld`).

## 2. Build

```sh
make -j$(nproc)
```

Everything goes to `build/`. The build happens in two stages, and it is
worth understanding why:

1. The system C compiler builds a **bootstrap** compiler,
   `build/alefc-bootstrap`.
2. The bootstrap compiler, using its own native back-end, compiles the
   compiler's sources again and produces `build/alefc`.

A compiler that compiles itself (*self-hosting*) is the classic first big
test of a compiler: the compiler's own source is one of the largest and most
demanding programs it will ever see.

The main results are:

| File | What it is |
|---|---|
| `build/alefc` | the **driver** — the command you use, like `gcc` |
| `build/alef-cc` | the compiler proper (front-end, IR, back-ends) |
| `build/alef-as` | the table-driven assembler |
| `build/alef-ld` | the linker |
| `build/cpm` | a Z80 emulator with a small CP/M, to run Z80 programs (built by `make test` or `make build/cpm`) |

## 3. Test

```sh
make -j$(nproc) test
```

This runs every suite (about eight minutes with parallel jobs on a desktop
machine) and must end without failures. Chapter 14 of the book explains what
each suite checks and why. Individual suites have their own targets, for
example `make test-samples` or `make test-ir`; see [Testing](testing.md).

## 4. Your first program

`samples/01_hello.l` is the smallest Alef program:

```c
#include <alef.h>

void
main(void)
{
	print("hello world\n");
}
```

Compile it twice, through the two back-end families:

```sh
build/alefc    -o hello  samples/01_hello.l   # C99 back-end + the system C compiler
build/alefc -6 -o hello6 samples/01_hello.l   # native amd64 back-end
./hello; ./hello6
```

```
hello world
hello world
```

The `-6` flag (a tribute to Plan 9's `6c`, the amd64 compiler) selects the
native back-end. Without it, `alefc` translates Alef into C99 and hands the
result to the system's C compiler. Ask for the C file itself and read it:

```sh
build/alefc -o hello.c samples/01_hello.l
```

## 5. Look inside the compiler

The most instructive thing you can do with a compiler is look at its
intermediate stages. Take this function (`sum.l`):

```c
#include <alef.h>

int
sum(int n)
{
	int i, s;

	s = 0;
	for(i = 1; i <= n; i++)
		s += i;
	return s;
}

void
main(void)
{
	print("%d\n", sum(10));
}
```

**The IR** (Chapter 4A) — the representation every native back-end consumes:

```sh
build/alefc -6 -d R -S -o /dev/null sum.l
```

```
func export @sum(%0:i32) i32 {
	slot $0 size 4 align 4
	...
b1:
	%6:ptr = address $2
	%7:i32 = load %6
	%8:ptr = address $0
	%9:i32 = load %8
	%10:i32 = cmp.le.s %7, %9
	br %10, b2, b4
```

**The assembly** (Chapters 6 and 9):

```sh
build/alefc -6 -S -o sum.s sum.l
```

```
sum:
	push rbp
	mov rbp,rsp
	sub rsp,64
	mov [rbp-64],rbx
	...
```

Compare the two listings: you are looking at instruction selection and
register allocation at work.

## 6. Other machines

`alefc --print-targets` lists the **products** — named combinations of
architecture, ABI and platform (see
[Targets and packaging](design/targets-and-packaging.md)):

```
8080-bare  8080-cpm  amd64-bare  amd64-linux  ez80-bare  ez80-cpm
r800-bare  r800-cpm  riscv64-bare  riscv64-linux  z180-bare  z180-cpm
z280-bare  z280-cpm  z80-bare  z80-cpm
```

`alefc --print-target-info z80-cpm` describes one of them.

### An Alef program on a Z80 under CP/M

```sh
make build/cpm
build/alefc --target=z80-cpm -o HELLO.COM samples/01_hello.l
build/cpm HELLO.COM
```

```
hello world
```

The same source, the same front-end and the same IR — only the back-end,
the runtime and the output format changed. That is what *retargetable*
means.

### A C program on a Z80

C programs include standard headers (`<stdio.h>`), and those must be the
headers of the *target's* C library, never the host's. The build stages the
headers of `alef/libc` for each cross product, so nothing needs preparing:

```sh
build/alefc --target=z80-cpm -o HELLO.COM hello.c
build/cpm HELLO.COM
```

For a product with its own C library the driver adds that library's
headers (`build/targets/<product>/include` in the source tree,
`lib/alef/targets/<product>/include` once installed) and tells the
preprocessor never to fall back to `/usr/include`. Without that second
step, a host header such as glibc's `struct _IO_FILE` would be compiled for
a 16-bit machine and rejected. Mixing host and target headers is one of the
most common mistakes in cross-compilation; a cross compiler prevents it by
construction.

An installed toolchain (`make install PREFIX=…`) carries, for every
product, its libraries in `lib/alef/targets/<product>/lib` and its C headers
in `lib/alef/targets/<product>/include`.

### RISC-V

The RISC-V product always links statically: RISC-V dynamic linking is not
implemented yet (see Chapter 15), so the driver chooses a static link by
itself and refuses `-shared` and `-pie` with an explanation. This program reports its result through
the exit status, which needs no library at all:

```c
int
sum(int n)
{
	int i, s = 0;

	for(i = 1; i <= n; i++)
		s += i;
	return s;
}

int
main(void)
{
	return sum(10);
}
```

```sh
build/alefc --target=riscv64-linux -o sum-rv sum.c
qemu-riscv64 ./sum-rv; echo "exit=$?"
```

```
exit=55
```

### Bare metal

For programs with no operating system at all — firmware, ROM images, boot
loaders — read [Bare-metal builds](design/bare-metal.md).

## 7. Install

```sh
make install PREFIX=$HOME/.local        # or /usr/local, as root
```

`ALEF_TARGETS="amd64-linux z80-cpm"` restricts the build and the installation
to the products you need.

## Where to go next

* Learn the language: [User's guide](language/users-guide.md).
* Learn how the compiler works: the [book](book/README.md), starting from
  Chapter 1.
* Find your way in the source tree: [Repository tour](repository-tour.md).
* Follow a compiler course with this code: [Study guide](study-guide.md).
