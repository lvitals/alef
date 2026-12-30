# Part II½ — The middle-end

# Chapter 4A. The middle-end: the Alef IR, lowering and verification

> **Where this chapter fits.** Between the front-end (Chapters 3–4) and the
> back-ends (Chapters 5–7) sits an intermediate representation, the
> **Alef IR**: every native back-end generates code *only* from it. This
> chapter describes that layer. Read it before Part III.

## 4A.1 The problem an IR solves

Look at the compiler as a pipeline with *m* source languages on one side and
*n* machines on the other. Without a shared middle layer, each back-end has to
understand the whole front-end: every kind of AST node, every rewrite the
type checker has already done, every special case of Alef *and* of C. With
two languages and eight processors (amd64, RISC-V 64, 8080, Z80, Z180, eZ80,
R800, Z280), that coupling is the dominant cost of the compiler.

An **intermediate representation** cuts the problem in two:

```
        Alef (.l) ─┐                         ┌─► amd64
                   ├─► front-end ─► IR ─►────┼─► riscv64
           C (.c) ─┘                         └─► 8080 / Z80 / Z180 / eZ80 / R800 / Z280
```

* The front-end only has to answer the question *"what does this program
  mean?"*, and writes the answer in the IR.
* Each back-end only has to answer *"how do I do this on my machine?"*, and
  reads nothing but the IR.

This is the classical design of almost every production compiler (GCC's
GIMPLE and RTL, LLVM IR, the Go compiler's SSA, the Plan 9 compilers'
`Prog` lists). The Alef IR is much smaller than any of those on purpose:
it is meant to be read, end to end, by a student in an afternoon
(`alef-cc/middle/ir.h` is about 400 lines).

## 4A.2 Where the code lives

| File | Role |
|---|---|
| `alef-cc/middle/ir.h` | The IR data structures: the contract between middle and back-end. |
| `alef-cc/middle/ir.c` | Constructors (`ir_function_new`, `ir_emit`, `ir_load`, …), the textual dump (`ir_dump`). |
| `alef-cc/middle/lower.c` | **Lowering**: the only code that reads the AST and writes IR. |
| `alef-cc/middle/verify.c` | The **verifier**: checks that every function is well formed before a back-end sees it. |
| `alef-cc/middle/inline.c` | Inlining of small functions of the unit (amd64 only). |
| `alef-cc/middle/opt.c` | The IR optimiser: folding, common subexpressions, private slots, dead code (amd64 only). |
| `alef-cc/backend/backend.h` | What a back-end must implement (`irfunc`, `irglobal`, `finish`, `print`). |
| `target/compilation_context.h` | The `CompilationContext` passed to every stage (target, data model, options). |

The dependency rules are strict. The front-end half of them is enforced by a
test (`make test-architecture`, `tools/check_compiler_architecture/`), which
fails the build if any front-end file names a `Target`, a `Backend`, an
architecture or an old machine-state global:

```text
frontend -> TargetInfo (data model only)
middle   -> frontend AST (only inside lower.c) + IR + TargetInfo
backend  -> IR + Target + ISA tables
ISA      -> no compiler layer at all

Frontend  -X->  Backend/Arch      (forbidden)
Backend   -X->  Node / Type / Sym (forbidden: the back-end never sees the AST)
```

The back-end half is enforced by construction: `backend.h` declares the IR
types only as opaque `struct` names and never includes a front-end header.
A rule that is checked by a machine survives refactorings; a rule that only
lives in a comment does not. That is a good lesson in itself.

## 4A.3 Design decisions

The IR was designed with a short list of explicit decisions. Each one is a
trade-off worth discussing in class.

1. **Not SSA.** A temporary may be assigned more than once. Values that meet
   at a join point go through a temporary or a stack slot. SSA (static single
   assignment) makes many optimisations simpler but requires φ-functions and
   an out-of-SSA pass; this project chose correctness and simplicity first,
   and measures before optimising (see 4A.8).
2. **No registers, no opcodes, no ABI.** Nothing in the IR names a machine
   register or instruction. Integer and pointer *widths* are types; the
   pointer width comes from the target's data model (`TargetInfo`); each
   back-end lowers `CALL` and `RETURN` through its own calling convention.
3. **Locals live in slots.** Lowering puts every local variable and parameter
   in a stack *slot* and accesses it with `LOAD`/`STORE`. Temporaries carry
   values only within one expression or across one join. This makes lowering
   trivially correct; promoting slots to registers is the back-end's job.
4. **Aggregates live in memory.** A `struct`, `union` or Alef `aggr`/`adt` is
   handled through pointers. An `IrAggregate` records its size, alignment and
   *scalar leaves* (every scalar field at its byte offset), which is exactly
   what a back-end needs to apply a calling convention such as System V's
   eightbyte classification.
5. **A construct that cannot be lowered is an error, never a guess.** If
   `lower.c` meets something it does not support it records a reason
   (`lower_why()`); for a back-end that generates from the IR this is a
   compile-time error. *Fail loudly, never generate wrong code* — the same
   principle as Section 5.8.

## 4A.4 The vocabulary of the IR

A **module** owns globals, functions and aggregate descriptions. A
**function** owns typed **temporaries** (`%0`, `%1`, …), stack **slots**
(`$0`, `$1`, …) and **basic blocks** (`b0`, `b1`, …). A block is a straight
list of **instructions** that ends in a control transfer.

Types (`IrType`):

| Type | Meaning |
|---|---|
| `i8`, `i16`, `i32`, `i64` | integers; signedness is a property of the *operation*, not of the type |
| `f32`, `f64` | IEEE floating point |
| `fx` | C `long double` wider than `double` (the target's extended format) |
| `ptr` | a pointer; its width belongs to the target's data model |
| `void` | no value |

Operations (`IrOp`), grouped:

| Group | Operations |
|---|---|
| values | `CONST`, `ADDRESS` (of a global, slot or function), `CAST`, `NEG` |
| memory | `LOAD`, `STORE`, `COPY` (aggregate copy), `ALLOCA` |
| arithmetic | `ADD`, `SUB`, `MUL`, `DIV`, `MOD` |
| bits | `AND`, `OR`, `XOR`, `SHL`, `SHR` |
| comparison | `CMP` with a predicate (`eq`, `ne`, `lt`, `le`, `gt`, `ge`) |
| control | `BRANCH`, `JUMP`, `SWITCH`, `RETURN`, `CALL` |
| variadics | `VASTART`, `VAARG`, `VAEND`, `VACOPY` |
| other | `ASM` (GNU inline assembly, kept as written), `FRAME` (Alef `par` arms) |

Signedness (`IrSign`) is carried only by operations whose meaning depends on
it: `DIV`, `MOD`, `SHR`, ordered comparisons, and the integer side of `CAST`.
This is the same choice LLVM makes (`sdiv`/`udiv`, `icmp slt`/`icmp ult`):
a 32-bit pattern of bits is neither signed nor unsigned until an operation
interprets it.

## 4A.5 Seeing the IR: a worked example

The driver can print the IR of every function it lowers: `-d R` asks the
compiler for the IR dump. Take this small Alef program:

```c
#include <alef.h>

int
sum(int n)
{
	int i, s;

	s = 0;
	for(i = 1; i <= n; i++)
		s += i;
	return s;
}

void
main(void)
{
	print("%d\n", sum(10));
}
```

```sh
build/alefc -6 -d R -S -o sum.s sum.l
```

prints (abridged to `sum`):

```text
func export @sum(%0:i32) i32 {
	slot $0 size 4 align 4          ; n
	slot $1 size 4 align 4          ; s
	slot $2 size 4 align 4          ; i
b0:                                 ; entry: spill the parameter, s = 0, i = 1
	%1:ptr = address $0
	store.i32 %0, %1
	%2:i32 = const 0
	%3:ptr = address $1
	store.i32 %2, %3
	%4:i32 = const 1
	%5:ptr = address $2
	store.i32 %4, %5
	jump b1
b1:                                 ; loop test: i <= n (signed)
	%6:ptr = address $2
	%7:i32 = load %6
	%8:ptr = address $0
	%9:i32 = load %8
	%10:i32 = cmp.le.s %7, %9
	br %10, b2, b4
b2:                                 ; body: s += i
	%11:ptr = address $1
	%12:i32 = load %11
	%13:ptr = address $2
	%14:i32 = load %13
	%15:i32 = add %12, %14
	store.i32 %15, %11
	jump b3
b3:                                 ; step: i++
	%16:ptr = address $2
	%17:i32 = load %16
	%18:i32 = const 1
	%19:i32 = add %17, %18
	store.i32 %19, %16
	jump b1
b4:                                 ; exit
	%20:ptr = address $1
	%21:i32 = load %20
	ret %21
}
ir: 2 lowered, 0 fell back
```

(The `;` comments were added for this book; the real dump has none.)

Things to notice, in the order a student usually discovers them:

* The `for` loop became **four basic blocks**: entry, test, body, step, plus
  the exit block. This is the textbook translation of structured control
  flow into a control-flow graph (CFG).
* Every variable access is an `address` followed by a `load` or `store`.
  That is decision 3 of Section 4A.3 at work: the IR is deliberately naive.
* The comparison is `cmp.le.s`: *signed* less-or-equal, because `i` and `n`
  are `int`.
* Nothing says "register", "`eax`" or "`a0`".

The same IR then becomes three very different programs. On amd64
(`alefc -6 -S`) the back-end keeps `s`, `i` and `n` in the callee-saved
registers `r12`, `rbx` and `r13`; on RISC-V (`--target=riscv64-linux -S`)
the selector loads and stores through the frame; on the Z80
(`--target=z80-cpm -S`) a 16-bit `int` lives in register pairs and in
`(ix+d)` frame cells and the comparison becomes `sbc hl,de` followed by a
sign/overflow test. One meaning, three machines: that is the point of an IR.

> **Exercise.** Compile the same file with `--target=z80-cpm -o SUM.COM` and
> run it in the bundled CP/M emulator (`build/cpm SUM.COM`). Then change
> `int` to `lint` (Alef's `long`) and compare the Z80 assembly: what happens
> to the loop when the variables no longer fit in one register pair?

## 4A.6 Lowering: from AST to IR

`alef-cc/middle/lower.c` is the only reader of the AST in the middle and
back-end layers. Its structure follows the grammar:

* **Expressions** are lowered recursively and return the temporary that holds
  their value. A compound assignment such as `*p += x` evaluates the l-value
  `*p` exactly once — a property that is easy to break when each
  back-end walks the AST on its own, and that the IR guarantees in one
  place for every target.
* **Statements** create blocks and branches. `break` and `continue` (including
  Alef's `break N`) are resolved with a stack of loop records (`struct Loop`),
  labels with a table keyed by the label symbol.
* **Alef concurrency** (`proc`, `task`, `chan`, `alt`, `par`) is lowered to
  calls into the runtime library `libalef` (Chapter 11). A `par` arm becomes a
  separate IR function whose locals live in the frame of the enclosing
  function (`IrFunction.frameof` and the `FRAME` operation).
* **C-only features** — variadic functions, `alloca`, GNU inline assembly,
  `__attribute__((constructor))`, aliases, visibility — have explicit IR
  representations rather than back-end special cases.
* **Undefined-behaviour checks** for `-fsanitize=undefined` are inserted here,
  during lowering, only for C sources: overflow tests, null and alignment
  checks, bounds checks become ordinary IR branches to calls of the
  `__ubsan_handle_*` runtime.

## 4A.7 Verification

Before any back-end sees a module, `ir_verify()` (`verify.c`) checks it:
every operand refers to an existing temporary of the right type, every block
ends in a terminator, every branch target belongs to the same function,
aggregates referenced by calls belong to the module, alignments are powers of
two, and so on. A failure is an internal compiler error with a precise
message — the IR equivalent of an assertion, but for a whole data structure.

Verifiers are cheap to write and catch bugs at the moment a pass breaks the
invariants, not three passes later in a crashing program. LLVM runs its
verifier between passes in debug builds for the same reason.

## 4A.8 From IR to machine code: back-end side

A back-end implements the `Backend` descriptor of `alef-cc/backend/backend.h`:

```c
struct Backend {
	TargetArchId arch;
	int  (*irsupports)(const CompilationContext*, const struct IrFunction*);
	void (*irfunc)(const CompilationContext*, const struct IrFunction*);
	void (*irglobal)(const CompilationContext*, const struct IrGlobal*);
	void (*finish)(const CompilationContext*, const struct IrModule*, char*);
	void (*print)(const CompilationContext*, const struct IrModule*, char*);
	void (*toplevelasm)(const CompilationContext*, const char*);
};
```

`backend.c` is the *registry*: it is the only file that knows which back-ends
a given build of the compiler contains (selected by the product descriptors in
`products/*.mk`, Section 5.9).

Because lowering is deliberately naive, the first IR-based selectors produced
code about 2.4× larger than the old AST-walking selector on amd64 (about 2×
on the Z80). The project then reduced that cost in small, measured steps —
without changing the IR or the `Backend` contract:

| Milestone | self-hosted `alef-cc` `.text` | `tests/native` (161 programs) `.text` |
|---|---|---|
| First IR selector (reference) | 4,233,889 | 215,298 |
| Step 1: rematerialisation and direct slot addressing | 2,970,538 (−29.8%) | 154,090 (−28.4%) |
| Step 2: value in register, `cmp`/`jcc` fusion, fallthrough | 2,316,350 (−45.3%) | 134,726 (−37.4%) |
| Step 3: locals in callee-saved registers | 2,002,941 (−52.7%) | 124,924 (−42.0%) |

| `tests/bench/bench.c` (user CPU time) | time |
|---|---|
| Step 2 (before register allocation of locals) | 0.63 s |
| Step 3 | 0.32 s |
| `gcc -O0`, same machine | 0.23 s |

On RISC-V, rematerialisation alone reduced the `.text` of the 143 native test
programs from 137,283 to 105,923 bytes (−22.8%). The commands that produce
these numbers are part of the build: `make measure-code-size` and
`make measure-speed`.

The amd64 back-end then gained five more steps, in this order in the
pipeline:

1. **Inlining** (`ir_inline()`). A direct call of a small `static` function
   already seen in the unit is replaced by its body. Variadic functions,
   recursion, inline assembly, `alloca`, `setjmp` and aggregates passed by
   value are left as calls.
2. **IR optimisation** (`ir_optimize()`). Constants are folded; a pure
   expression computed twice *in one block* is computed once; a slot whose
   address never escapes is replaced by the value last stored in it; what
   nothing reads is removed. Loads of any other memory stay, because the IR
   does not say which are `volatile`.
3. **Immediates.** A constant that fits a sign-extended 32-bit field is
   encoded in the instruction.
4. **Indexed addresses.** `base + index*scale + displacement` becomes the
   memory operand.
5. **Peephole** (`peep.c`). Copies, reloads of a frame word still in a
   register, and dead moves are removed from the instruction chain.

`make measure-speed` runs the programs in `tests/bench/` and checks what they
print. User CPU time, same machine:

| Program | before these steps | after |
|---|---|---|
| `bench` | 0.313 s | 0.151 s |
| `fib` | 0.169 s | 0.102 s |
| `hash` | 0.119 s | 0.035 s |
| `matmul` | 0.094 s | 0.021 s |
| `nbody` | 0.138 s | 0.053 s |
| `primes` | 0.079 s | 0.026 s |
| `sort` | 0.156 s | 0.053 s |
| `tree` | 0.135 s | 0.102 s |

Two amd64 techniques are worth studying in the source because they are
textbook material implemented in a few hundred lines:

* **Switch lowering.** After collecting all case labels, the amd64 back-end
  chooses a jump table when there are at least four constant cases, the range
  has at most 1024 positions and at least 50% of them are occupied. The value
  is normalised by the smallest case and checked with one *unsigned*
  comparison (which also rejects values below the range). Each table entry is
  a five-byte `jmp rel32`, so no data relocations are needed. Otherwise the
  linear `cmp`/`je` chain is kept. `make test-switch-lowering` checks both
  decisions; on a 70-case switch the object shrank by 15% and the number of
  `cmp` instructions went from 71 to 2.
* **Liveness and spilling.** Before encoding, the amd64 instruction stream
  ("Six", `six.h`) runs a backwards fixed-point liveness analysis over its
  CFG: each instruction records `use`, `def`, `livein` and `liveout` masks for
  the general and the XMM register files; calls model the System V argument
  registers and caller-saved clobbers; inline assembly is a conservative
  barrier. Values live across a fixed-register operation are spilled
  explicitly (balanced `push`/`pop` for general registers, 8-byte stack slots
  for XMM — amd64 has no XMM push), and the generator proves at every function
  boundary that the spill balance is zero.

## 4A.9 How the IR is tested

| Test | What it checks |
|---|---|
| `tests/ir/<name>.{l,c}` + `<name>.ir` | *Golden files*: the dump of a source must equal the expected IR exactly. A name containing `.z80.` is lowered for the 16-bit data model. |
| sweep over `tests/native`, `tests/c99`, `samples` | every source lowers with no fallback, no verifier failure, no crash |
| `tests/ir/abi`, `tests/ir/abi-wide` | caller and callee compiled one through the IR and the other by the host C compiler, linked together and run: an independent check of the calling convention |
| `tests/unit/test_ir.c` | unit tests of the IR library itself |

All of it runs with `make test-ir` (and as part of `make test`).

## 4A.10 Summary and further reading

* The IR is the contract between "what the program means" and "how a machine
  does it"; it is small, typed, not SSA and free of machine concepts.
* Lowering (`lower.c`) is the single reader of the AST; verification
  (`verify.c`) protects every back-end from malformed input.
* Optimisation was added *after* correctness, in measured steps, inside the
  back-ends.

Suggested reading: A. Aho, M. Lam, R. Sethi, J. Ullman, *Compilers:
Principles, Techniques, and Tools*, 2nd ed., chapters 6 (intermediate code)
and 8–9 (code generation, data-flow analysis); K. Cooper, L. Torczon,
*Engineering a Compiler*, chapter 5 (intermediate representations).

> **Exercises.**
> 1. Write a three-line C function with an `if`/`else` and predict its IR
>    before running `alefc -6 -d R -S`. Where were you wrong?
> 2. Find, in `lower.c`, where `break N` is resolved. Why does it need a
>    stack of loops rather than a single "current loop" variable?
> 3. The IR is not SSA. Take the dump of `sum` above and rewrite it by hand
>    in SSA form. Where do you need φ-functions?
> 4. Add a deliberate bug to `verify.c`'s caller (skip the verifier) and
>    break an invariant in `lower.c`. Which test fails first, and how far
>    from the cause?
