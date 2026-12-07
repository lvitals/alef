# Hosted runtime (`libalef/rt/`, builds `libalefrt`)

The runtime of programs built for **hosted Linux on amd64**, and the support
library of the compiler itself. It is organised by operating system ×
architecture, like `runtime/`.

| Folder | Contents |
|---|---|
| `common/fmt`, `common/utf`, `common/bio` | Plan 9's formatted printing (`print`, user-defined verbs), UTF-8 runes and buffered I/O (`Biobuf`) |
| `common/ubsan` | the runtime of `-fsanitize=undefined` (`libalefubsan6.a`) |
| `posix/` | Plan 9 system interfaces implemented on POSIX (`exec`, `rfork`, `errstr`, `notify`, …) |
| `posix/alef/` | the Alef **concurrency runtime** on POSIX threads: processes, tasks, channels, `alt`, `par`, locks |
| `posix/<arch>/` | architecture-specific pieces, such as the task context switch (`amd64/switch_amd64.S`) |

`common/fmt`, `common/utf` and `common/bio` are adapted from
[`anton2920/alef-plan9port`](https://github.com/anton2920/alef-plan9port), a
backport of plan9port's `lib9` and `libbio` (MIT; see
`include/compat/LICENSE-plan9port`).

Programs for the cross targets use `runtime/` instead. Build through the
top-level `Makefile`. See Chapter 11 of the
[book](../../docs/en/book/11-runtime.md).
