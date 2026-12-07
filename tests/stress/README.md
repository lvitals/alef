# Concurrency stress programs

Alef programs that hammer the runtime (`libalef/rt/posix/alef/`)
with many procs and tasks at once: synchronous and buffered channels,
`alt` (including alt against alt, and variant-protocol channels), the
`?c`/`c?` polling idiom, `unalloc` of a channel right after its last
use, every lock of `<alef.h>`, guarded blocks and guarded caselists,
tasks mixed with procs, nested `par`, `private`, and mass creation of
procs and tasks. Each prints only deterministic totals, so a wrong
result fails as surely as a crash.

- `make test-stress`: the normal build (part of `make test`).
- `make test-tsan`: the same programs linked against a runtime and
  libalefstd built with `-fsanitize=thread` (`build/tsan/`); any data
  race ends the run with a report (`halt_on_error`). `task.c` announces
  its stack switches to ThreadSanitizer as fibers in that build.
- `make test-native-samples`: through `alefc -6`, via the `stress/`
  entries of `tests/native-samples.list`.

A new program goes in as `<name>.l`
plus `expected/<name>.out`, and a `stress/<name>` line in
`tests/native-samples.list`.
