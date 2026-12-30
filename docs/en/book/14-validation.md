# Part VI — Evaluation

# Chapter 14. Testing a compiler

How do you know a compiler is correct? Not by proof — a production compiler
is far too large — and not by its own unit tests alone. This chapter
explains the test strategy of the toolchain as a piece of engineering you
can reuse: which questions each kind of test answers, where the expected
answers (the *oracles*) come from, and how defects are turned into
permanent knowledge.

## 14.1 The oracle problem

A test needs an *oracle*: something that says what the right answer is. For
an ordinary function the oracle is the specification. For a compiler the
output is a program, and two very different programs can both be correct.
Comparing generated assembly against a stored copy is therefore a weak test:
it fails on every harmless change and passes on a wrong program whose text
happens to look right.

Good compiler tests use oracles that observe **behaviour**:

| Oracle | Question it answers | Example in this toolchain |
|---|---|---|
| **Expected output** | Does the compiled program print / return what the source means? | `samples/` (stdout compared to `samples/expected/`), `tests/native/` (exit status) |
| **A reference compiler** | Does the same program behave the same when compiled by `gcc`? | differential fuzzing, `make test-fuzz` |
| **Reference values** | Does the math library return the known correct results? | `make test-libm` |
| **Another route of the same compiler** | Do two code-generation routes produce equivalent programs? | `make test-pipeline-parity` (Section 14.4) |
| **The compiler itself** | Does a compiler built by this compiler still pass everything? | self-hosting, `make test-selfhost` |
| **Must be rejected** | Is an invalid program refused with a diagnostic? | `tests/c99-diag/`, `tests/native-diag/`, `tests/cback-diag/` |

Golden *text* comparisons are used only where text is the contract — for
example the IR dumps of `tests/ir/`, whose purpose is to make a change in
lowering visible to the reviewer.

## 14.2 The layers of the test suite

`make test` runs everything; no test runs as a side effect of `make` or
`make install`. The suites form layers, from the smallest unit to whole
programs:

| Layer | What it checks | Where | Make target |
|---|---|---|---|
| **Unit** | one compiler source file or format in isolation: lexer, symbol table, tree helpers, the amd64 encoder, the Obj6 round trip, the target registry | `tests/unit/test_*.c` | built by `make test` |
| **Architecture rules** | the dependency rules between compiler layers (Chapter 4A) | `tools/check_compiler_architecture` | `test-architecture` |
| **IR** | lowering and the verifier, with golden dumps | `tests/ir/`, `tests/unit/test_ir.c` | `test-ir` |
| **Table coverage** | every opcode the amd64 encoder uses is described in `x86_64.tab` | `tools/check_six_coverage` | `check-six-coverage` |
| **Encoder comparison** | every form of every opcode `asm6.c` writes, printed as `-S` prints it and assembled by `alef-as`, gives the same bytes | `tests/unit/test_encoders.c` | built into the test program |
| **Language samples** | one Alef program per language feature, output compared | `samples/` | `test-samples`, `test-native-samples` |
| **Syntax** | every production of the grammar | `tests/syntax/` | `test-syntax` |
| **Native programs** | Alef and C programs compiled natively, run, status checked | `tests/native/` | `test-native`, `test-riscv64-native`, `test-z80-native` |
| **C99** | language features C libraries need (VLAs, `_Complex`, bitfields, ABI classes, inline assembly, …) | `tests/c99/` | `test-c99` |
| **Assembler, objects, linker** | encoding, object mode, multi-file links, archives, PIC/PIE, ELF input | `tests/asm/`, `tests/objmode/`, `tests/link/` | `test-asm`, `test-object`, `test-link`, `test-elf-input` |
| **Libraries** | the C library, `libm`, `libposix`, the staged sysroot | `libc/`, `tests/libm/`, `tests/posix/` | `test-alef-libc`, `test-libm`, `test-libposix` |
| **Targets** | freestanding images, the six Z80-family CPUs, data models, product packaging | `tests/bare/`, `tests/cpus/`, `tests/data-model/` | `test-bare`, `test-cpus`, `test-data-model`, `test-target-matrix` |
| **Concurrency** | channels, `alt`, `par`, processes and tasks under load | `tests/conc/`, `tests/stress/` | `test-stress`, `test-tsan` |
| **Self-host** | the compiler compiled by itself | — | `test-selfhost` |

Notice the shape: many small, fast, precise tests at the bottom (a failing
unit test names the function at fault) and fewer, slower, broader tests at
the top (a failing self-host says only that *something* is wrong, but it
exercises combinations no small test thinks of). Both are necessary.

The suite selects itself from the configured products: the amd64 suites run
when an amd64 product is built, the Z80 suites when a Z80-family product is
built, and the RISC-V suite only where `qemu-riscv64` is installed (it is
*skipped*, not failed, otherwise).

## 14.3 Testing with real programs

The strongest evidence that a C front-end is correct is that it compiles
large programs written by other people, *without modifying them*. Real code
uses the language in ways a test author does not imagine: unusual
declarator nesting, macros that expand into rare constructs, system headers
full of extensions. The C library sources (`libc/`) and the toolchain's own
source play that role inside the repository; larger applications are used
as acceptance tests outside it.

The rule that makes this work is: **never modify the program to make it
compile.** A failure is always a defect, either in the compiler or in a
missing feature, and it is investigated as such (Section 14.6).

## 14.4 Two routes, one meaning: parity testing

The amd64 back-end can emit machine code directly or emit assembly text for
`alef-as` (Section 5.4). Two routes to the same result are a gift for
testing: each is an oracle for the other. `make test-pipeline-parity`
builds the same programs both ways and compares, *separately*, exit status,
standard output, standard error and a file each program writes — because a
program can exit with the right status while printing the wrong text.

At the object level, the two routes are not byte-identical, and the
differences are explained rather than ignored: the assembler keeps a local
symbol for every label, and the table chooses the general form of some
instructions where the direct encoder chooses a short one. A difference
that cannot be explained this way is a defect.

## 14.5 Robustness: timeouts, stress, fuzzing and soak

Some defects never show up in a test that runs once.

* **Timeouts.** Every test that runs the compiler or a compiled program is
  wrapped in a timeout. A compiler that loops forever has no exit status to
  fail with; without a timeout, the suite would hang instead of failing.
* **Stress and race detection.** Concurrency defects depend on
  interleavings. `tests/stress/` runs channels, `alt` and processes under
  load, and `make test-tsan` runs the runtime under ThreadSanitizer, which
  reports data races even when the program happens to produce the right
  output.
* **Differential fuzzing.** `make test-fuzz` generates a hundred random,
  well-defined programs, compiles each with `alefc` and with `gcc`, and
  compares their output; `make fuzz FUZZ_SEED=… FUZZ_N=…` runs as many as
  you like. The generator must avoid undefined behaviour, or a difference
  would prove nothing.
* **Soak.** `make soak SOAK_SECONDS=…` runs a key-value server written in
  Alef (`tests/stress/kvserver.l`), built by both back-ends, under load for
  as long as you ask, to expose leaks and slow corruption that no short
  test reaches.

## 14.6 The loop that finds defects

Almost every defect is found by the same loop. It is the actual method of
the project, and it is worth adopting for any compiler work:

1. take a real, unmodified source file;
2. compile it and stop at the first diagnostic or wrong behaviour;
3. **find the root cause**, with a minimal reproduction when possible — and
   with a debugger when the reported line cannot be trusted (bisect the file
   at function boundaries; break on every failure return of the encoder to
   see which cause fires; run the compiler under `gdb --args` and interrupt
   it to see where it hangs);
4. fix the cause in the compiler, never work around it in the source;
5. add a permanent test that fails without the fix;
6. run the whole suite again.

Three corollaries follow. A diagnostic must say what it saw, not only that
something failed. An exit status is not an output comparison. And a failure
whose appearance depends on the memory allocator — it happens at "the 166th
declaration" in one build and elsewhere in another — almost always means an
uninitialised field, not a property of the input.

## 14.7 Classes of defect and the rules they teach

Defects in a compiler fall into a few recurring classes. Each class teaches
a design rule, and the rule is worth more than the individual fix:

| Class | Typical example | Rule |
|---|---|---|
| **Uninitialised field** | a flag left as heap garbage creates a cycle in a linked list only for some allocation patterns | zero every record when it is created |
| **Narrowed node treated as authoritative** | a struct's first member aliasing the whole object and giving it the member's size | take sizes from the declared type, not from a rewritten node |
| **Silent truncation** | 32-bit temporaries in constant folding; `strtol` saturating at `LONG_MAX` | compute in the widest type; negate in unsigned arithmetic |
| **Range-blind matching** | a 32-bit immediate form matching any constant | check the union of the signed and unsigned ranges |
| **Register hygiene** | fixed registers of division and shifts; nested evaluators; upper bits left dirty by a narrow promotion | spill before; write a test that dirties the register on purpose |
| **Dispatch on a name** | a driver dropping `-march`; a hard-coded machine number in the linker | thread the target through every stage; decide from data, not names |
| **Lookahead interaction** | two lexer rules sharing a trigger token, the second losing a token | merge rules that share a trigger |
| **Parse-time guess** | comma operator versus tuple | undo the guess in every context that proves it wrong |
| **Silent wrong link** | a same-file address embedded as an immediate in an object | emit a symbol plus a relocation whenever the output is an object |
| **Scale limit** | fixed tables too small for a real file | size for real programs; diagnose instead of truncating |

## 14.8 Measuring what the tests reach

`make coverage` builds the compiler with `gcov` instrumentation, runs the
suites and reports line and branch coverage per file. Coverage is a tool for
finding *untested* code, not a score to maximise: a file reached only by
the integrated analysis (the parser, for example) is better tested by
positive and negative source programs than by artificial unit tests that
build syntax trees by hand.

## 14.9 Threats to validity

Every test strategy has blind spots, and an honest report names them.
Tests on emulators (RISC-V under QEMU, the Z80 family under the CP/M
emulator) validate the code against the emulator's model of the CPU, not
against silicon. Differential testing inherits the reference compiler's
choices wherever the language leaves behaviour implementation-defined.
Real programs exercise what they use, which is mostly C, so Alef's own
concurrency features rely on the dedicated suites of Section 14.5.

## Exercises

1. Pick a sample from `samples/`, break one line of the expected output in
   `samples/expected/`, and run `make test-samples`. Which oracle caught it?
2. Write a C program whose output differs between two *correct* compilers.
   Why must a differential fuzzer never generate such a program?
3. Remove the timeout from one test runner in `tools/testrun/` (in a scratch
   copy) and explain what would happen to `make test` if the compiler looped
   forever.
4. Choose one row of the table in Section 14.7 and find, in the compiler's
   source, the code that applies its rule.
