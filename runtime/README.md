# Target runtimes (`runtime/`)

Code that `alefc` links into programs built for the **cross targets** —
the Z80 family and RISC-V, on CP/M and on bare metal. It is organised by
platform × architecture. (Programs for hosted Linux on amd64 use
`libalef/rt/` instead.)

| Folder | Contents | Library built |
|---|---|---|
| `bare/<arch>/` | freestanding helpers with no operating-system calls: software arithmetic for `long`, `float` and `double` on CPUs without it, and scratch storage | `rtsoft-<cpu>.a` |
| `cpm/<arch>/` | the CP/M console and file runtime (BDOS calls) | `libcpm-<cpu>.a` |
| `alef/` | the portable Alef **concurrency runtime**: channels, `alt`, `par`, processes and tasks as coroutines; `alef/<arch>/` holds the context switch | `libalef-<cpu>.a`, `libalef-riscv64.a` |

Why two runtime trees? `libalef/rt/` is built with the host C compiler and
uses POSIX threads; `runtime/` is compiled **by `alefc` itself** for machines
that may have no operating system at all. Keeping them apart keeps that
difference visible. See Chapters 11 and 13 of the
[book](../docs/en/book/README.md).
