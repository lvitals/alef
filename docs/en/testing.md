# Testing: a practical guide

[Chapter 14 of the book](book/14-validation.md) explains *why* the tests are
organised the way they are. This page is the practical companion: how to run
them, how to read a failure and how to add a test of your own.

## Running the tests

```sh
make -j$(nproc) test          # everything; must end with no FAIL line
make test-samples             # one suite
make test-native test-c99     # several suites
```

A passing check prints `ok: <name>`; a failing one prints `FAIL…: <name>`
with the reason, and `make` stops with a non-zero status. Tests that must be
rejected print `ok (rejected): <name>`.

The suites that need an emulator find it by name or through a variable:

| Variable | Default | Used by |
|---|---|---|
| `QEMU_RISCV64` | `qemu-riscv64` | `test-riscv64-native`, `test-bare` (skipped when absent) |
| `QEMU_X86_64` | `qemu-x86_64` | `test-bare` |
| `CPM` | `build/cpm` | the Z80-family suites |
| `ALEF_TARGETS` | `all` | selects the products, and therefore the suites |

Long-running checks are separate targets, never part of `make test`:

| Target | What it does |
|---|---|
| `make fuzz FUZZ_SEED=1 FUZZ_N=5000` | differential fuzzing against `gcc` |
| `make soak SOAK_SECONDS=3600` | runs a server under load for the given time |
| `make valgrind` | runs the link suites under Valgrind |
| `make coverage` | builds with `gcov` and reports per-file coverage |
| `make measure-code-size`, `make measure-speed` | code-size and speed measurements |

## The suites at a glance

| Folder | Kind of test | Expected result is… |
|---|---|---|
| `tests/unit/test_*.c` | unit tests of one compiler file | built into the test program |
| `tests/ir/` | IR golden dumps | the stored dump |
| `tests/multi-unit/` | one program split over several `.l` files | output of the linked program |
| `samples/` | one program per Alef feature | `samples/expected/<name>.out` (stdout) |
| `tests/syntax/` | every grammar production | compiles and runs |
| `tests/native/` | native back-end programs | `tests/native/expected/<name>.exit` (exit status) |
| `tests/c99/` | C language features | the program exits with status 0 |
| `tests/c99-diag/`, `tests/native-diag/`, `tests/cback-diag/` | invalid programs | the compiler must reject them (and not crash) |
| `tests/asm/`, `tests/objmode/`, `tests/link/` | assembler, objects, linker | per test |
| `tests/tab2c/` | tables with one mistake each (`bad/`), correct tables (`good/`) | the diagnostic on the first line; accepted |
| `tests/bare/`, `tests/cpus/`, `tests/z80c/` | freestanding and Z80-family programs | exit status / console output in the emulator |
| `tests/conc/`, `tests/stress/` | concurrency | output, and no race under TSan |
| `tests/alef-libc/`, `tests/libm/`, `tests/posix/`, `tests/libc-c/` | the C library | reference values / exit status |

## Adding a test

The rule from Chapter 14: **every defect is closed by a test that fails
without the fix.** Choose the suite whose oracle matches what you want to
check.

**A native program** — the most common case. Write a program that computes
something and returns it as the exit status (so it needs no I/O library),
and store the expected status:

```sh
cat > tests/native/shift_by_var.l <<'EOF'
/* Shifts by a variable amount, including 0 and 31. */
extern void exit(int);

int
shl(int x, int n)
{
	return x << n;
}

void
main(void)
{
	if(shl(1, 0) != 1)   exit(1);
	if(shl(1, 31) >= 0)  exit(2);
	if(shl(3, 4) != 48)  exit(3);
	exit(0);
}
EOF
echo 0 > tests/native/expected/shift_by_var.exit
make test-native
```

Returning *which* check failed (1, 2, 3 …) rather than a plain "failed"
makes the failure message tell you where to look.

**A C feature** — put a self-checking program in `tests/c99/`; it must exit
with status 0 when everything holds.

**A rejected program** — put it in `tests/c99-diag/`; the test passes when
the compiler refuses it with a diagnostic and does not crash.

**A language sample** — add `samples/NN_name.l` and its expected standard
output `samples/expected/NN_name.out`.

## Reading a failure

1. Re-run only the failing suite.
2. Reproduce by hand with the same command the runner used (the runners in
   `tools/testrun/` print the failing step).
3. Look at the intermediate stages: `alefc -6 -d R -S` for the IR,
   `alefc -6 -S` for the assembly (see [Getting started](getting-started.md#5-look-inside-the-compiler)).
4. Reduce the program until every remaining line is needed to fail.
5. Fix the cause, keep the reduced program as the new test.
