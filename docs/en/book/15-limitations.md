# Chapter 15. Limitations and design boundaries

Every engineering system has boundaries, and knowing them is part of
understanding the system. This chapter lists what the toolchain deliberately
does not do and what it does not do *yet*, component by component. For each
item it says why the limitation exists and, where it is known, what lifting
it would require. The plan for future work is kept in the
[project status](../project-status.md) page.

One principle governs all of them: **an unsupported construct is refused
with a diagnostic, never compiled into wrong code.** A limitation is
therefore something you will see as an error message, not something you
will discover at run time.

## 15.1 Language coverage

* **Concurrency needs a runtime.** Alef's `proc`, `task`, channels, `alt` and
  `par` are lowered onto `libalef`: POSIX threads on hosted amd64,
  coroutines on RISC-V and on the Z80 family. A target without a concurrency
  runtime (`amd64-bare`) refuses these constructs at compile time
  (`refuseconc()`), with an error at the line of the construct, because
  there is nothing to run them on.
* **C dialects.** C89, C99 and C11 are accepted, with the GNU extensions real
  code uses. C23 (`nullptr`, `constexpr`, `[[attributes]]`) is not.
* **C11 atomics** are implemented with sequentially consistent semantics for
  every `memory_order`. That is always *correct* — a stronger order than
  requested — but it gives up the performance that weaker orders allow.

## 15.2 Front-end

* **Two languages, one lexer.** Alef has a single namespace for types and
  identifiers; C has separate ones. C mode resolves names through a scoped
  symbol table (`symtab.c`); Alef mode still relies on a few lexer
  heuristics that look at the following tokens (Section 3.2). They are
  correct for the language as specified, but they are the part of the
  front-end most sensitive to new syntax.
* **A dormant generator.** `pack.c` is the original channel-marshalling code
  generator. The current channel lowering does not use its protocol, so it
  is not reached by the tests; it stays until a decision is taken on
  reintegrating or removing that protocol.

## 15.3 Code generation and optimisation

* **A modest optimiser.** The IR-based back-ends rematerialise constants,
  address stack slots directly, fuse compares with branches, keep locals in
  callee-saved registers on amd64 and lower dense `switch` statements to
  jump tables (Chapter 4A). Only amd64 also inlines small functions, reuses
  common subexpressions and has a peephole pass, and it does so one block at
  a time: there is no global data-flow analysis and no real register
  allocator. The design orders the work
  *correctness first, then optimisation where measurement justifies it*.
* **The Z80 family** uses a stack/accumulator model (Section 7.2):
  arguments on the stack, values in `HL`. Arguments in registers, frameless
  leaf functions and 8-bit arithmetic directly in `A` would make the code
  denser.
* **The RISC-V selector** has received less optimisation than the amd64 one.
* **amd64 ABI corners.** More than eight floating-point parameters combined
  with `uint64` → x87 conversions, aggregates containing a `long double` of
  at most 16 bytes, and returning `_Complex long double` in `st0:st1` are not
  covered.

## 15.4 Assembler, linker and formats

* **Assembly text route.** The amd64 `-S` printer has no x87 instructions: a
  function using `long double` compiles through the direct encoder but not
  to text.
* **Zilog syntax.** A few spellings are missing from the assembler:
  `in f,(c)`, `out (c),0`, `$` as the current address, and `.rept`/`.org`
  with a value that is not yet known.
* **Linking.** amd64 produces static and dynamic executables, PIE and shared
  objects. RISC-V has position-independent code and static PIE, but no
  dynamic linking (no PLT/GOT for that architecture yet), hence no RISC-V
  shared objects: the driver links every RISC-V program statically and
  refuses `-shared` and `-pie` with that explanation. The general-dynamic TLS model (`__tls_get_addr`) is not
  generated; shared objects use initial-exec. Symbol versioning
  (`.gnu.version`) is not produced.
* **Architecture tables.** The `.REDZONE` and `.WORDSIZE` fields are parsed
  but not consumed, and there is no syntax for register aliases
  (sub-registers). The rule is to design such features when a back-end
  actually needs them, not before.

## 15.5 Libraries, runtime and platforms

* **No own dynamic loader.** Hosted programs link dynamically against the
  system's glibc or musl; the toolchain does not produce a `libc.so` or a
  loader of its own.
* **The hosted scheduler** uses `ucontext`, an obsolescent POSIX interface
  that is still available on the supported systems.
* **Floating point on the 8080.** `printf` and `strtod` do not format or
  parse floating point on the 8080.
* **Debugging.** On the Z80 family the DWARF output has line tables but not
  yet variables and types, and `gdb` has no Z80 unwinder.

## 15.6 Permanent non-goals

Some things are outside the design on purpose: the original Plan 9 code
generators (kept only as reading material), the Acid debugger, Windows, the
Plan 9 graphics and authentication libraries, AddressSanitizer and the
other shadow-memory sanitizers for user programs, and build systems such as
meson that accept only compilers they recognise by name. The reasons are
given in the [project status](../project-status.md#5-permanent-non-goals).

## Exercises

1. Compile an Alef program that uses a channel with `--target=amd64-bare`.
   Read the diagnostic and find the function that emits it.
2. Explain why implementing every `memory_order` as sequentially consistent
   is correct. Write a small program whose performance would improve with
   `memory_order_relaxed`.
3. Pick one item of Section 15.3 and sketch, in terms of the IR of
   Chapter 4A, what an implementation would have to change.
