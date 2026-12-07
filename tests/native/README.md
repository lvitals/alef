# Native back-end regression programs

Alef and C programs compiled with the native back-end (`alefc -6`), run,
and checked by their **exit status**. Each program computes something and
exits with a known value — usually 0 when every check holds, or the number
of the first check that failed — so it needs no I/O library and runs the
same way on every architecture.

| Path | Contents |
|---|---|
| `<name>.l` | the program (Alef, or C-style code in Alef syntax) |
| `expected/<name>.exit` | the expected exit status, one integer |

```sh
make test-native            # amd64
make test-riscv64-native    # RISC-V, under qemu-riscv64 (skipped without it)
make test-z80-native        # the Z80 family, under the CP/M emulator
```

The runners are `tools/testrun/run_native_tests.c` and its RISC-V and Z80
counterparts. Every compilation and every run is wrapped in a timeout, so a
compiler that loops forever fails the test instead of hanging the suite.

To add a test, see [Testing](../../docs/en/testing.md#adding-a-test).
