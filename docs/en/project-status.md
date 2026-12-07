# Project status and roadmap

This page is the single, current answer to *"what works, what is missing and
what comes next?"*. It describes capabilities, not the history of how they
were built; for how each part works, read the [book](book/README.md).

*Last reviewed: December 2026.*

## 1. How the project works

Four engineering rules govern all work on the toolchain. They are worth knowing
before reading the status, because they explain its order:

1. **Correctness → coverage → infrastructure → optimisation → new targets.**
   Work is done in that order. A code-generation bug found at any step goes
   back to the top of the queue immediately.
2. **Every bug closes with a regression test** that reproduces it (in
   `tests/`), and an item is only marked done when what it claims is entirely
   true.
3. **Permanent gate.** After each relevant step: `make test` (which includes
   the Z80-family and RISC-V suites), and `make test-selfhost` when the code
   generator changes (the self-hosted compiler is the largest program the
   amd64 back-end compiles).
4. **Fail loudly, never generate wrong code.** An unsupported construct is a
   compile-time error with a message, never silently wrong output.

## 2. What works today

| Area | Status | Tests |
|---|---|---|
| **Alef language** | Every production of the reference manual's grammar compiles and runs through both back-ends (C99 and native). Concurrency (`proc`, `task`, `chan`, `alt`, `par`), guarded blocks, `become`, `rescue`/`raise`/`check`, polymorphic and parameterised ADTs, tuples. | `samples/` (31 programs), `tests/syntax/`, `tests/conc/`, `tests/stress/` |
| **C99 front-end** | Real C programs and the real glibc and musl headers; `-std=` selection; `_Generic`, VLAs, designated initialisers, `_Complex`, GNU extensions used by real code (statement expressions, `typeof`, attributes, inline assembly). | `test-c99`, `test-alef-libc`, `test-libposix` |
| **Middle-end** | Every native back-end generates code only from the Alef IR; lowering, verifier, golden tests. | `make test-ir`, `make test-architecture` |
| **amd64 back-end** | System V ABI complete (aggregates, varargs, x87 `long double`, bitfields), jump tables, liveness and spilling, locals in callee-saved registers; PIC/PIE/`-shared`; self-hosting. | 160+ native programs, `test-selfhost`, `test-pipeline-parity` |
| **RISC-V 64 back-end** | Linux and bare metal; `-fPIC`/`-fPIE`/`-static-pie`. | native suite under `qemu-riscv64` |
| **Z80 family** | Six processors (8080, Z80, Z180, eZ80 in Z80 mode, R800, Z280), each its own architecture with table, assembler support, emulator mode, back-end, runtime and end-to-end tests, on CP/M and bare metal. | `make test-cpus`, `test-z80-native`, `test-bare` |
| **Assembler and linker** | Table-driven `alef-as`; `alef-ld` with archives (lazy, transitive), `.init_array`/`.fini_array`, ELF64 executables (static, dynamic, PIE), shared objects, ELF object *input*, raw images with memory maps. | `test-asm`, `test-link`, `test-object`, `test-elf-input` |
| **`alef/libc`** | C99 library with musl as its reference design, agnostic of architecture and OS, for 8/16/32/64-bit data models; `libposix.a` for Unix; `libm` checked against reference values. | `test-alef-libc`, `test-libm`, `test-libposix`, `test-libc-asm` |
| **Driver as `cc`** | `alefc` replaces `gcc` in Makefile, autotools and CMake builds through environment variables only. | `test-driver` |
| **Sanitizer** | `-fsanitize=undefined` with clang-compatible reports and the common `__ubsan_handle_*` ABI. | `test-driver` |
| **Production hardening** | ThreadSanitizer stress of the runtime; differential fuzzing against `gcc`; multi-hour soak of a real server; per-file unit tests of the front-end. | `test-tsan`, `test-fuzz`, `soak`, `test-units` |
| **Packaging** | Per-product builds (`ALEF_TARGETS`), filtered install, installed manifest, size gates. | `test-target-matrix`, `test-install-filter`, `test-size-gates` |

## 3. Open work on what already exists

These items improve targets that already work; none blocks the correctness of
what is there.

**Optimisation** (only where measurement justifies it)
- Peephole, CSE, dead-code elimination and inlining on amd64; global CFG
  analysis and continuous size gates.
- Z80 family: arguments in registers, leaf functions without a frame, 8-bit
  arithmetic directly in `A`, counting loops with `DJNZ`, `IY`/`EXX` in
  generated code (waits for register allocation); remaining density gap
  against SDCC.
- Optional: omit `mov $0,%al` before calls to non-variadic callees.

**C11 atomics** (`<stdatomic.h>` works with `seq_cst` semantics for 1/2/4/8-byte
integers and pointers)
- real `memory_order` semantics down to `__alef_atomic_*`, CAS `weak`/`strong`
  and success/failure orders, `atomic_signal_fence`;
- `*=`, `/=`, `%=`, `<<=`, `>>=` on atomics (CAS loop);
- lock-based fallback for non-lock-free objects; correct
  `ATOMIC_*_LOCK_FREE` per target;
- RISC-V AMO/LR-SC lowering and a Z80 atomicity model.

**Production confidence**
- longer differential-fuzzing campaigns and a richer generator (floating point, pointer arithmetic,
  tuples, aggregates in calls, channels);
- soak runs measured in days on both back-ends;
- raise front-end files below 80% line coverage (`init.c`, `main.c`,
  `pack.c`, `type2.c`).

**amd64 ABI corners**
- more than 8 floating-point parameters together with `uint64` → x87
  conversions; aggregates containing `long double` ≤ 16 bytes and returning
  `_Complex long double` in `st0:st1`.

**Z80 family**
- Z280: 8-bit loads with the extended addressing modes (the manual gives modes
  but not bytes);
- Zilog syntax still missing in the assembler: `in f,(c)`, `out (c),0`, `$`;
  `.rept`/`.org` with deferred values;
- inline assembly with 32-bit operands;
- preemption on bare metal (needs a board that declares its timer);
- `printf`/`strtod` floating point on the 8080;
- debugging: variables and types in DWARF, line tables of header functions,
  the Z80 unwinder in `gdb`.

**Linker and objects**
- RISC-V dynamic linking (PLT/GOT and `R_RISCV_*` dynamic relocations) — a
  prerequisite for RISC-V PIE with an interpreter and `.so`;
- formal policy for overlapping alias ranges in `.symtab`; `.data.rel.ro`.

**C library**
- a RISC-V build of `alef/libc` (the data model and the Linux system-call
  conventions are already described in `libc/config/riscv64.mk` and
  `libc/arch/riscv64/`); see Section 12.9 of the book.

**Known, deliberate limitations** are listed in Chapter 15 of the book.

## 4. Future work

Planned, not started. Each becomes a design document in `docs/*/design/`
when work begins.

- **eZ80 in ADL mode** — a separate 24-bit architecture and ABI (linear 16 MB
  space, `.SIS`/`.LIL` suffixes, 24-bit relocations in Obj6 and the linker,
  explicit Z80↔ADL call bridges). Normative source: Zilog UM0077.
- **RISC-V 32 (ILP32) and i386** — the data models (`ALEF_DM_ILP32`,
  `ALEF_DM_I386`), ELF32 in the assembler and linker, `riscv32.tab` and
  `i386.tab`, two new selectors (64-bit integers in register pairs; cdecl
  for i386), runtimes and libc, tests under `qemu-riscv32`/`qemu-i386`.
- **Compiling the Linux kernel** (`tinyconfig`, amd64, boot in QEMU), in
  three integration steps: `alefc` + GNU `as`/`ld`, then `alef-as`, then
  `alef-ld`. Requires the rest of GNU C (statement expressions, `asm goto`,
  kernel code model `-mcmodel=kernel`, `-mno-red-zone`, linker-script
  subset of `vmlinux.lds`).
- **A new back-end** (one of aarch64, i386 or 6502), and then an empirical
  decision on whether a generic machine IR/legaliser pays off.
- **Target infrastructure** only when something consumes it: `-mabi`
  variants, `.REDZONE` and `.WORDSIZE` in the tables, register aliases.

## 5. Permanent non-goals

- the original Plan 9 code generators (`8`, `k`, `q`, `v`) — reading material
  only;
- the Acid debugger (use `gdb`/`lldb`);
- Windows (it would require replacing the POSIX runtime layer);
- the Plan 9 graphics and authentication libraries (`libg`, `libframe`,
  `libauth`);
- meson as a build system for programs compiled with `alefc` (it only accepts
  compilers it recognises; supporting it would require `alefc` to pretend to
  be `gcc`);
- AddressSanitizer, ThreadSanitizer, MemorySanitizer for *user* programs
  (other runtimes with shadow memory; refused with a clear message);
- hosted CI: validation is local (`make test`), by decision.
