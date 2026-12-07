# Alef standard library (`libalef/std/`, builds `libalefstd`)

The part of the original Plan 9 Alef standard library that is written in
Alef itself. `make` compiles these files with `alefc` into
`build/libalefstd.a` (C99 route) and `build/libalefstd6.a` (native route);
programs get them through `<alef.h>`, `<bio.h>` and `<regexp.h>`.

The concurrency primitives of the original library (`chan.l`, `select.l`,
`task.l`, `sched.l`, `rendez.l`) are deliberately **not** here: channels,
processes and tasks are implemented by the runtime (`libalef/rt/posix/alef/`
on hosted amd64, `runtime/alef/` on the cross targets), which uses a
different design. See Chapter 11 of the [book](../../docs/en/book/11-runtime.md).

Each file here started as a byte-for-byte copy from the upstream Plan 9
`sys/src/alef/lib/port/` tree (unmodified — every one so far compiled
clean without needing a single source change) except where noted below.
Candidates are picked by hand. `extern` matters here in a way it
doesn't in C: this port's `gendata()` (codegen_c.c) only emits a real
C prototype for a plain (no `extern`) top-level declaration — `extern`
means "defined in another, separately compiled Alef unit" (cross-unit
linkage this port doesn't support yet — see alefrt.h's own note on
`typesig()`), so an Alef file *calling* one of these must declare it
bare (`int nrand(int);`, matching how `include/alef/alef.h` declares
`print`/`terminate`), never `extern`.

| File | Notes |
| --- | --- |
| `abs.l` | Trivial; also satisfies `<stdlib.h>`'s own `abs()` declaration exactly (same C signature), so no conflict even though it shadows a real libc symbol at link time (ELF symbol interposition - the norm for e.g. malloc replacement, not a hack specific to this file). |
| `hypot.l` | Pure algorithm (Moler/Morrison), no libc dependency. |
| `rand.l` | The real Mitchell/Reeds generator (`srand`/`lrand`/`nrand`/`frand`) - not `<stdlib.h>`'s `rand()`. |
| `arg.l` | `Arg`/`arginit`/`argopt`/`argf`, verbatim. |
| `fatal.l` | Rewritten on the runtime's fmt: `vseprint()` stands in for upstream's `doprint()`. |
| `pow10.l`, `strtoi.l`, `strtoui.l` | Verbatim. (`pow10.l` used to crash the C99 route: a trailing comma in its table initializer.) |
| `ref.l` | `Ref.inc/dec/ref`, verbatim. |
| `rwlock.l` | `RWlock`, with the embedded Lock as the named member `l` (upstream used an unnamed `Lock;`). |
| `regaux.l`, `regcomp.l`, `regerror.l`, `regexec.l`, `regsub.l`, `rregexec.l`, `rregsub.l`, `regcomp.h` | Plan 9 `libregexp` (`<regexp.h>`). Changes: libc headers included (our `<alef.h>` no longer declares libc names); `ReSuBlIsT`/`RePrOg` made `intern` (upstream relied on common symbols); `optimize()`'s `diff` is `lint` (a 32-bit assumption). |

Implemented in C by the runtime instead (libalef/rt/posix/alef/): `Lock` and
`QLock` (`adtlock.c` - they need atomics and must yield to the other tasks
of a proc), the `Biobuf` methods of `<bio.h>` (`biometh.c`, forwarding to
the runtime's libbio), and everything else `<alef.h>` declares (fmt, runes,
errors, `tokenize`, `readn`, ...).

Tests: `make test-stdlib` runs `tests/lib/*.l` through both the native and
the C99 route and compares each with `tests/lib/expected/`.
