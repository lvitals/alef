# The Alef libraries (`libalef/`)

The libraries that programs written in Alef link with on the **hosted**
target (Linux on amd64). They live together because a student reading
`alef.h` will meet both: some of its functions are written in C, others
in Alef itself.

| Folder | Library built | Written in | What it gives a program |
|---|---|---|---|
| [`rt/`](rt/README.md) | `libalefrt` (`.a`, `.so`, `libalefrt6.a`) | C | the **runtime**: processes, tasks, channels, `alt` and `par` on POSIX threads; Plan 9's formatted printing, UTF-8 and buffered I/O; the `-fsanitize=undefined` handlers |
| [`std/`](std/README.md) | `libalefstd` (`.a`, `libalefstd6.a`) | Alef | the **standard library**: regular expressions, `strtoi`, random numbers, `RWlock`, `Ref`, … |

`rt/` is compiled with the host C compiler; `std/` is compiled by `alefc`
itself, so it is also a test of the compiler.

A word that looks alike: **`libalef`**, without a suffix, is the name the
book gives to the *concurrency runtime* — the contract the compiler lowers
`proc`, `task`, channels, `alt` and `par` onto. On the hosted target it is
implemented in `rt/posix/alef/`; on the cross targets (Z80 family, RISC-V)
by the coroutine runtime in [`runtime/alef/`](../runtime/README.md).

See Chapter 11 of the [book](../docs/en/book/11-runtime.md).
