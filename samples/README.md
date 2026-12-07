# Alef language samples

Self-contained `.l` programs, one per language feature, meant to be read
alongside the [User's Guide](../docs/en/language/users-guide.md). Each one is
compiled, run, and its standard output compared with `expected/<name>.out`:

```sh
make test-samples                 # through the C99 back-end
make test-native-samples          # through the native back-end (-6)
../build/alefc -6 -o hello 01_hello.l && ./hello    # one sample by hand
```

Every sample gets `print`/`fprint`/`sprint`/`snprint`/`terminate` from a real
`#include <alef.h>` (`include/alef/alef.h` in this tree - see its own header
comment for exactly what it covers and why it's a small subset of the
original language's full standard library, not a port of it). A handful of
samples declare a few more functions themselves on top of that
(`12_error_handling.l`'s `malloc`/`free`/`memcpy`) because those aren't part
of that subset yet.

| File | Feature |
| --- | --- |
| `01_hello.l` | minimal program, `print` |
| `02_types.l` | scalar types (`byte`, `sint`/`int`/`lint` + unsigned, `float`), arrays |
| `03_pointers.l` | `&`/`*`, `alloc`/`unalloc` |
| `04_aggr.l` | `aggr`, unnamed-member promotion |
| `05_tuple.l` | `tuple`, the tuple operator, destructuring assignment |
| `06_functions.l` | prototypes, recursion |
| `07_control.l` | if/for/while/do/switch, the `::` iterator operator |
| `08_proc_chan.l` | `proc`, `chan`, `<-=`/`<-` |
| `09_alt.l` | `alt` (multiplexed channel select) |
| `10_task.l` | `task` (real cooperative scheduling, `libalef/rt/posix/alef/task.c`) vs. `proc` |
| `11_adt.l` | `adt`, methods, `intern`/`extern` visibility |
| `12_error_handling.l` | `check`, `rescue`, `raise` |
| `13_buffered_chan.l` | asynchronous (buffered) channels, `?c`/`c?` can-recv/can-send |
| `14_stdlib.l` | real standard library functions (`libalef/std/`, built into `build/libalefstd.a`), not just the language |
| `15_par.l` | `par` (parallel execution, joined at the closing brace) |
| `16_guarded_block.l` | guarded blocks `!{ ... }`, including a guarded function body |
| `17_locks.l` | `QLock`, `Lock`, `Ref`, `canlock` |
| `18_iterators.l` | the iterator operator `lo::hi` in expressions, arguments and nested loops |
| `19_alloc.l` | `alloc`/`unalloc` of basic types, aggregates, arrays of pointers and channels |
| `20_varargs.l` | the `...` formal parameter, `va_arg`, wrapping print with `vseprint` |
| `21_become.l` | `become` (constant-stack tail calls, a channel-driven state machine) |
| `22_poly.l` | polymorphic types: `(alloc T)`, `typeof`, `zerox`, `:=` |
| `23_resource_server.l` | a resource server (the guide's alarm server): reply channels in tuples, polling with `?c` and an always-full channel, `break 2`, the double-click detector |
| `24_chan_misc.l` | channels as data: arrays of channels, `==`/`!=`, `&`/`*`/`sizeof`, channels of channels, sending aggregates and pointers |
| `25_misc.l` | unnamed formal parameters (`main(int, byte**)`) |
| `26_param_adt.l` | parameterized adts: `adt Stack[T]`, bound `Stack[int]` and unbound `Stack`, narrowing a bound member with `:=` (copy) and `=` (move) |
| `27_variant_chan.l` | variant-protocol channels `chan(int, byte*, Point)`, demultiplexed by an `alt` on the receiver's type |
| `28_initializers.l` | file-scope initializers (nested braces, sparse `[i] v`, omitted dimension, adt), and every kind of constant: hex/octal, character escapes, float exponents, rune strings `$"..."` |
| `29_operators.l` | bitwise and shift operators, every compound assignment, `continue N`, aggr promotion of a function argument |
| `30_bio_regexp.l` | the Alef libraries: `<bio.h>`'s `Biobuf` adt and `<regexp.h>` (regcomp/regexec/regsub/regerror) |
| `31_procs.l` | `Rendez` sleep/wakeup between procs and tasks, `ALEF_stack`, `ALEF_rflags`, `doprint` |
