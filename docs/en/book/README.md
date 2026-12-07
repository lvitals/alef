# The book: *The Alef Language and its Native Toolchain*

A textbook on compiler construction, built around a complete, working
toolchain. Each chapter explains one part of the compiler — the problem it
solves, the classic techniques, and the decisions this implementation took —
and points to the source files where you can see it at work.

Start with the [preface](00-preface.md): it summarises the book and suggests
reading paths.

| Part | Chapter |
|---|---|
| | [Preface](00-preface.md) |
| **I — The language** | [1. Introduction: goals, scope and overview](01-introduction.md) |
| | [2. The Alef language](02-language.md) |
| **II — The front-end** | [3. Preprocessing, lexing, parsing, symbols and types](03-frontend.md) |
| | [4. Alef as a superset of C](04-c-compatibility.md) |
| **II½ — The middle-end** | [4A. The Alef IR, lowering and verification](04a-middle-end.md) |
| **III — Code generation** | [5. Back-end architecture and the retargeting boundary](05-backend-architecture.md) |
| | [6. The amd64 native back-end](06-amd64-backend.md) |
| | [7. The Z80 and RISC-V back-ends; anatomy of a new target](07-other-backends.md) |
| **IV — Machine descriptions, assembler, linker** | [8. Architecture description tables (`.tab`)](08-tab-format.md) |
| | [9. The assembler](09-assembler.md) |
| | [10. Object files, relocation and the linker](10-objects-and-linker.md) |
| **V — Runtime and libraries** | [11. The concurrency runtime](11-runtime.md) |
| | [12. The C library and the platform model](12-libc.md) |
| | [13. Freestanding and bare-metal execution](13-freestanding.md) |
| **VI — Evaluation** | [14. Testing a compiler](14-validation.md) |
| | [15. Limitations and design boundaries](15-limitations.md) |
| | [Appendices: driver reference, reserved words, glossary](16-appendices.md) |

For a course built on this book, see the [study guide](../study-guide.md).
