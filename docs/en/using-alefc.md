# Using `alefc` as your C compiler

`alefc` is a compiler *driver*, like `gcc` or `clang`: one command that runs
the preprocessor, the compiler, the assembler and the linker in the right
order. It accepts the usual `gcc` options, so existing C projects can be
built with it **by changing environment variables only** — without editing
their `Makefile`, `configure.ac` or `CMakeLists.txt`.

The complete option list is `alefc --help`, the manual page `alefc(1)`
(`man alefc` once installed, `man -l man/1/alefc` in the source tree) and
[Appendix A of the book](book/16-appendices.md). This page explains how the
driver fits into real build systems.

## 1. A driver is a contract

Build systems assume a great deal about a C compiler. A few examples of
what they rely on, and how `alefc` honours each:

| Build systems expect … | `alefc` |
|---|---|
| `cc -c foo.c` writes `foo.o` in the current directory | yes; with several sources, one `.o` each |
| `-I -D -U -std= -include -isystem` work | yes |
| `-O2 -Wall -pipe -pthread …` are accepted | accepted; warning and tuning options that do not apply are ignored |
| `-lm -lpthread -ldl` work | the functions are already in the C library; the options are accepted |
| `-L dir -l name` find libraries | yes: `.a` preferred with `-static`, `.so` otherwise |
| `-Wl,…` reaches the linker | common options are translated (`-s`, `-e`, `-T`, `-static`, `-rpath`); harmless ones (`--as-needed`, `--gc-sections`, …) are ignored; unknown ones are ignored with a warning |
| `-MD -MMD -MP -MF -MT` write dependency files | yes |
| `--version`, `-dumpversion`, `-dumpmachine`, `-E`, `-fsyntax-only` | yes |

The rule behind these choices: **ignore what cannot change the meaning of
the program, refuse what would.** An optimisation level can be ignored; an
unsupported sanitizer cannot.

## 2. Environment variables

| Variable | Meaning |
|---|---|
| `CC=alefc` | the standard way to choose the compiler |
| `ALEFC_FLAGS` | options **appended** to every invocation — for projects that hard-code their flags |
| `ALEFC_CSTD` | default C dialect when no `-std=` is given |
| `ALEF_SYSINC` | the system include directory (for example a sysroot's `include`) |
| `ALEF_NOSTDINC=1` | never fall back to the host's `/usr/include` (cross compilation) |
| `ALEF_ROOT` | the root of an installed toolchain |
| `ALEFINC` | the directory of the Alef headers |
| `ALEF_ARCH` | default architecture when no `--target` is given |

## 3. Three build systems

**make**

```sh
make CC=alefc
# a project that hard-codes flags: add yours through ALEFC_FLAGS
make -e CC=alefc ALEFC_FLAGS=-static
```

**autotools**

```sh
CC=alefc ./configure && make
```

**CMake**

```sh
CC=alefc cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

**meson is not supported.** Meson recognises compilers by family
(gcc, clang, …) and refuses others. Supporting it would require `alefc` to
pretend to be `gcc`, which would make every diagnostic and every feature
test lie. Use one of the build systems above.

## 4. Static or dynamic, own libc or the host's

By default a hosted program links dynamically against the system's C
library. With an `alef/libc` sysroot you can build fully static programs
that depend on nothing on the host:

```sh
make install-alef-libc DESTDIR=$HOME/alef-sysroot PREFIX=/usr
ALEF_SYSINC=$HOME/alef-sysroot/usr/lib/alef/include ALEF_NOSTDINC=1 \
    alefc -static -o prog prog.c
```

A program that needs third-party shared libraries (`libncursesw.so`, …)
must use the dynamic mode, because those libraries exist only for the host's
C library.

Position-independent code and shared libraries work as with `gcc`:
`-fPIC`, `-fPIE`, `-pie`, `-static-pie`, `-shared`, `-fvisibility=`
(Section 10.6a of the book).

## 5. Finding undefined behaviour

`-fsanitize=undefined` inserts run-time checks for undefined behaviour into
C code and reports it in the same format as clang:

```c
#include <limits.h>
int main(int c, char **v) { int x = INT_MAX; x += c; return x == 0; }
```

```sh
alefc -fsanitize=undefined -o ub ub.c && ./ub
```

```
ub.c:2: runtime error: signed integer overflow: 2147483647 + 1 cannot be represented in type 'int'
```

The checks are inserted while lowering C to the IR (`alef-cc/middle/lower.c`)
and reported by a small runtime with the standard `__ubsan_handle_*`
interface. Individual checks can be chosen:
`signed-integer-overflow`, `integer-divide-by-zero`, `shift`, `null`,
`vla-bound`, `alignment`, `bool`, `bounds`, `float-cast-overflow`,
`pointer-overflow`, `unreachable`, `builtin`. `-fno-sanitize-recover`
stops at the first report; `UBSAN_OPTIONS=halt_on_error=1:exitcode=N`
does the same at run time.

AddressSanitizer, ThreadSanitizer and MemorySanitizer are refused with a
clear message: they need a different runtime, with shadow memory, which is
outside the design.

## 6. Cross compilation

`--target=<product>` selects any product listed by `alefc --print-targets`.
When compiling C for a cross product, the driver uses that product's own C
headers (`lib/alef/targets/<product>/include`) and never the host's — see
[Getting started](getting-started.md#a-c-program-on-a-z80). `ALEF_SYSINC`
overrides that choice with another header tree.
