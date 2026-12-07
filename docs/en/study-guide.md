# Study guide: a compiler course with real code

Compiler textbooks teach each phase with small, clean examples. Production
compilers show how the phases behave when the input is a real language and
the output is a real machine — but they are usually too large to read. This
toolchain sits in between: it compiles real C and runs on real CPUs, yet
every phase lives in a handful of files you can read in an afternoon.

This guide maps the topics of a typical compilers course to the book and to
the source files, and proposes exercises for each. A suggested 14-week
schedule is at the end.

**Before you start:** build and test the tree, and try the commands of
[Getting started](getting-started.md). Keep the
[repository tour](repository-tour.md) at hand.

## 1. The shape of a compiler

| Read | Book Chapter 1; the pipeline diagram |
|---|---|
| Code | `alefc/main.c` (the driver), `alef-cc/main.c` (the compiler's entry) |
| Key idea | a compiler is a pipeline of representations: text → tokens → tree → IR → machine instructions → bytes → executable |

**Exercises.** Run `strace -f -e trace=execve build/alefc -6 -o hello
samples/01_hello.l` (install `strace` if needed) and list every program the
driver starts. For each, name
its input and output representation.

## 2. Lexical analysis

| Read | Chapter 3.1–3.2 |
|---|---|
| Code | `alef-cc/frontend/lex.c` |
| Key ideas | longest match; keywords as identifiers looked up in a table; why the lexer of a C-like language needs feedback from the parser (*the typedef problem*) |

**Exercises.** Find where numeric literals are scanned and add support for a
digit separator (`1'000'000`). Explain why `T * x;` cannot be tokenised
correctly without knowing whether `T` is a type.

## 3. Syntax analysis

| Read | Chapter 3.3; Chapter 2 for the grammar of the language |
|---|---|
| Code | `alef-cc/frontend/parl.y` (bison, LALR(1)) |
| Key ideas | LALR(1) parsing; shift/reduce conflicts and how `%expect` documents the accepted ones; precedence declarations |

**Exercises.** Run `bison -Wcounterexamples` on `parl.y` and explain one of
the reported conflicts. Add a new operator with its own precedence level.

## 4. Semantic analysis

| Read | Chapters 3.4–3.9 and 4 |
|---|---|
| Code | `decl.c`, `symtab.c`, `type.c`, `type2.c`, `type3.c`, `tree.c` |
| Key ideas | symbol tables with scopes and separate namespaces (C has four); type checking as a tree walk; implicit conversions; the difference between a declaration and a definition |

**Exercises.** Write a C program in which the same identifier is a typedef,
a struct tag, a label and a variable, and trace how each is resolved. Find
the rule that implements C's *usual arithmetic conversions*.

## 5. Intermediate representation

| Read | Chapter 4A (essential) |
|---|---|
| Code | `alef-cc/middle/ir.h`, `lower.c`, `verify.c`; tests in `tests/ir/` |
| Key ideas | why an IR (the *m × n* problem); temporaries, slots and basic blocks; lowering control flow to branches; a verifier as an executable specification of the IR |

**Exercises.** Dump the IR of a `switch`, a `for` loop and a `&&`
expression (`alefc -6 -d R -S`) and draw the control-flow graph of each.
Do the exercises at the end of Chapter 4A.

## 6. Code generation

| Read | Chapters 5 and 6 |
|---|---|
| Code | `alef-cc/backend/backend.h` (the back-end contract), `alef-cc/backend/amd64/` |
| Key ideas | instruction selection; register allocation and spilling; the calling convention (System V AMD64: argument classes, the stack frame); floating point in separate registers |

**Exercises.** Compile a function with nine `double` parameters and find,
in the assembly (`-S`), which arguments travel in registers and which on the
stack. Compare a `switch` with 3 cases and one with 30: where does the jump
table appear?

## 7. Retargeting

| Read | Chapter 7, Chapter 8 |
|---|---|
| Code | `alef-cc/backend/riscv64/`, `alef-cc/backend/z80/`, `isa/tables/*.tab`, `target/target.c` |
| Key ideas | what changes between machines (registers, word size, calling convention) and what does not (front-end, IR); describing an instruction set as data |

**Exercises.** Compile the same function for `amd64-linux`, `riscv64-linux`
and `z80-cpm` and compare the code size. Read one instruction in
`isa/tables/riscv64.tab` and decode its bit layout by hand.

## 8. Assembling and linking

| Read | Chapters 9 and 10 |
|---|---|
| Code | `alef-as/`, `objfmt/obj6.c`, `objfmt/elf64.c`, `alef-ld/link.c` |
| Key ideas | two-pass assembly and label resolution; relocations (what the assembler cannot know); symbol resolution and archive selection; ELF segments; PIC, the GOT and the PLT |

**Exercises.** Compile two files that call each other with `-c`, and find
the relocation that connects them. Explain why a library function is only
pulled from an archive when something references it.

## 9. Run-time systems

| Read | Chapters 11, 12 and 13 |
|---|---|
| Code | `libalef/rt/posix/alef/`, `runtime/alef/`, `libc/`, `runtime/bare/` |
| Key ideas | what the compiler expects from the runtime; channels and scheduling; startup code (`crt1`); freestanding execution with no operating system |

**Exercises.** Build a bare-metal Z80 image with a memory map
([Bare-metal builds](design/bare-metal.md)) and run it in the emulator.
Trace how a `chan` send becomes a call into the runtime.

## 10. Testing and engineering

| Read | Chapters 14 and 15; [Testing](testing.md) |
|---|---|
| Code | `tests/`, `tools/testrun/` |
| Key ideas | test oracles; self-hosting; differential testing; turning every defect into a regression test |

**Exercises.** Add a native test (see [Testing](testing.md)) for a C feature
of your choice. Run `make test-fuzz` and explain why the generator must
avoid undefined behaviour.

## A 14-week schedule

| Week | Topic | Reading | Lab |
|---|---|---|---|
| 1 | Overview, building the toolchain | Ch. 1 | build, test, first programs |
| 2 | The source language | Ch. 2 | write Alef programs from `samples/` |
| 3 | Lexical analysis | Ch. 3.1–3.2 | extend the lexer |
| 4 | Parsing | Ch. 3.3 | a new operator in `parl.y` |
| 5 | Symbols and types | Ch. 3.4–3.9 | trace name resolution |
| 6 | C as a second input language | Ch. 4 | compile a C library function |
| 7 | Intermediate representation | Ch. 4A | IR dumps and CFGs |
| 8 | Instruction selection | Ch. 5, 6.1–6.3 | read `select.c` |
| 9 | Calling conventions, floating point | Ch. 6.4–6.8 | ABI exercises |
| 10 | Retargeting and machine descriptions | Ch. 7, 8 | compare three back-ends |
| 11 | Assembler and object files | Ch. 9, 10.1–10.2 | relocations |
| 12 | Linking, PIC, dynamic linking | Ch. 10.3–10.7 | a two-file program, a shared library |
| 13 | Runtimes and bare metal | Ch. 11–13 | a Z80 ROM image |
| 14 | Testing a compiler | Ch. 14–15 | add a regression test |
