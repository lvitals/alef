# Build tools (`tools/`)

Programs used **by the build and the tests**, compiled with the host C
compiler into `build/tools/`. None of them is part of the toolchain you
install.

| Folder | Role |
|---|---|
| `tab2c/` | compiles the architecture tables `isa/tables/*.tab` into C headers |
| `gen_architectures/` | generates `build/isa/architectures.h`, the list of architectures |
| `check_six_coverage/` | checks that every opcode of the amd64 encoder is described in `x86_64.tab` |
| `check_compiler_architecture/` | checks the dependency rules between compiler layers (`make test-architecture`) |
| `cpm/` | a Z80/Z180 emulator with a small CP/M, used to run Z80-family programs (`build/cpm`) |
| `testrun/` | the test runners, one per suite, written in C (shared helpers in `util.c`) |
| `compare_codegen/` | compares the machine code of two x86-64 executables (sizes, instruction counts, REX prefixes, opcodes, per function); `make compare-codegen ALEF_BIN=… REF_BIN=…` |

They are built automatically when a target needs them; for example
`make test` builds the test runners and `make check-six-coverage` builds and
runs the table check.
