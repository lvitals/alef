# The Alef Language and its Native Toolchain

### Design, Specification and Implementation of a Concurrent Systems Language and a Table-Driven Retargetable Compiler

---

## Abstract

Alef is a concurrent systems programming language designed by Phil Winterbottom for Plan 9 from Bell Labs. It combines C-like expressions with a substantially different type system (tuples, abstract data types, polymorphic types, channels), language-level concurrency (processes, coroutine tasks, synchronous and buffered channels, a fair `alt` select) and exception primitives, without garbage collection.

This book describes a complete re-implementation of Alef as a native, self-hosted and operating-system-agnostic toolchain written in portable C99. The toolchain accepts Alef *and* a large, practically validated subset of C99 as input; it generates code for amd64, RISC-V and the Zilog Z80 through per-architecture backends that share a single front-end; and it assembles and links without invoking `gcc`, `clang` or GNU binutils. The instruction encoders are not hand-written per architecture: they are driven by declarative *architecture tables* (`.tab` files) that are compiled ahead of time and validated at build time. A C library with musl as its reference design, a table-driven assembler, an object-file format, a linker, an ELF64 writer with dynamic-linking support and a runtime for Alef's concurrency primitives complete the system.

The text is organised like a compiler textbook. Part I specifies the language. Part II covers the front-end: lexical analysis with parser feedback, an LALR(1) grammar, symbol tables with separate C namespaces, type checking and the disambiguation problems that arise when one front-end serves two languages. Chapter 4A covers the middle-end: the Alef IR, the lowering of the AST into it and its verifier. Part III covers code generation: instruction selection, register management by spilling, calling conventions (System V AMD64 in detail), floating point, aggregates, variadic functions, bitfields, and the design of the retargeting boundary. Part IV covers the table format, the assembler, the object format and the linker. Part V covers the runtime and the C library, including freestanding builds for machines with no operating system. Part VI explains how a compiler is tested and where the design draws its boundaries.

Throughout, the design is checked the way a production-ready compiler must be: against large third-party C code compiled without modification, against the toolchain's own C library and its complete math library (executed against reference values), against the toolchain's own source (it compiles itself), and against a regression suite of native programs that runs on amd64, on RISC-V under emulation and on the Z80 family under a CP/M emulator. Chapter 14 explains how such a test strategy is built.

**Keywords:** Alef, concurrent programming, compiler construction, retargetable code generation, table-driven assembler, System V ABI, C99, freestanding execution, linker.

---

## How to read this book

The chapters are independent enough to be read selectively.

| If you want to … | Read |
|---|---|
| know what Alef is and what it can express | Chapters 1–2 |
| understand how one front-end can serve Alef and C | Chapters 3–4 |
| see how source becomes machine code | Chapters 4A–7 |
| add a new CPU architecture | Chapters 7–8 (and 12 for its libc) |
| understand assembling, objects and linking | Chapters 8–10 |
| understand concurrency in the runtime | Chapter 11 |
| build programs for bare metal | Chapters 12–13 |
| learn how a compiler is tested | Chapter 14 |

Conventions. Code in `monospace` is source, output or an identifier of the implementation. Names of source files are given relative to the repository root (`alef-cc/frontend/lex.c`). Numbers of tests and translation units are measured values reported by the project's test suites at the time of writing; they characterise the scale of the validation, not an upper bound. The notation *(Alef)* marks behaviour of `.l` sources and *(C)* behaviour of `.c` sources when the two differ.

## Contents

**Part I — The language**
1. Introduction: goals, scope and overview of the toolchain
2. The Alef language

**Part II — The front-end**
3. Front-end architecture: preprocessing, lexing, parsing, symbols and types
4. Alef as a superset of C: compatibility mechanisms

**Part II½ — The middle-end**
4A. The Alef IR, lowering and verification

**Part III — Code generation**
5. Back-end architecture and the retargeting boundary
6. The amd64 native back-end
7. The Z80 and RISC-V back-ends and the anatomy of a new target

**Part IV — Assembling, objects and linking**
8. Architecture description tables (`.tab`)
9. The assembler
10. Object files, relocation and the linker

**Part V — Runtime and libraries**
11. The concurrency runtime
12. The C library and platform model
13. Freestanding and bare-metal execution

**Part VI — Evaluation**
14. Testing a compiler
15. Limitations and design boundaries

**Appendices**
A. Driver command-line reference
B. Alef reserved words and operator table
C. Glossary
