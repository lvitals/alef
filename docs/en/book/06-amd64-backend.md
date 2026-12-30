# Chapter 6. The amd64 native back-end

> **Where the code is.** `alef-cc/backend/amd64/` is split by
> responsibility: `select.c` (instruction selection from the IR), `emit.c`
> (instruction stream, data layout, the `Backend` descriptor), `listing.c`
> (assembly text for `alef-as`), `object.c` (Obj6 object and standalone ELF),
> `peep.c` (the peephole pass), `asm6.c` (the encoder) and `six.h`/`amd64.h` (shared declarations).

The amd64 back-end (`alef-cc/backend/amd64/`) is the oldest and most exhaustively validated back-end and the reference for the others. It selects instructions from the IR (Chapter 4A), encodes them (REX prefixes, ModRM/SIB bytes) with a small hand-written encoder, and produces either a standalone ELF executable or an `Obj6` object for the linker. It implements the System V AMD64 ABI. This chapter describes its design, decision by decision.

## 6.1 Overview and vocabulary

Instruction selection (`select.c`) produces a chain of `Inst` records (`six.h`): an opcode (`AMOV`, `AADD`, `AJLO`, …), a destination and a source `Adres` (an addressing form: register `Dreg`, memory `Dmem` with an arbitrary base register, an optional scaled index register and a displacement, absolute `Dabs`, constant `Dconst`, and a symbol reference for relocations). The encoder (`asm6.c`, `six_encode()`) turns the chain into bytes in two passes. The register file is the sixteen general registers `Rax…R15` (numbered as in hardware, so that "register number" and "encoding" coincide) plus `Xmm0…Xmm7` for SSE. Two register files never share an operand slot: the *opcode* always says which file an operand uses.

## 6.2 Frame layout and the register model

**Frame.** Each function has the standard prologue `push rbp; mov rbp,rsp; sub rsp,N` and epilogue `mov rsp,rbp; pop rbp; ret`, with `N` rounded up to the target's stack alignment (16). Locals live at negative offsets from `rbp` (offsets computed by the front-end's scope machinery); parameters received in registers are immediately *spilled* to their own frame slots (`spillparams()`), so that every parameter is a memory variable like a local. Parameters passed on the caller's stack (the seventh onward) are addressed at positive offsets `[rbp+16]`, `[rbp+24]`, … — memory that nothing in the function body writes, stable for the whole call and needing no copy.

**Registers as an expression stack.** Expression evaluation is a recursive descent (`gen_expr(node, depth)`) in which the result of a sub-expression is left in the register `scratch[depth]`. `scratch[]` has eight entries: `Rax, Rcx, Rdx, Rbx, R8, R9, R10, R11`. `R8`/`R9` double as the fifth and sixth ABI argument registers, but the two uses never overlap: `docall()` loads the argument registers only after each argument (and any nested call it needed) has finished using them as scratch. The first two scratch registers are `Rax` and `Rcx`, which is not an accident (see 6.4).

**Register pressure by spilling.** This is not a register allocator (no graph colouring, no linear scan). When an operation needs the whole scratch array to itself — a call, a division (fixed `RAX`/`RDX`), a shift (count in `CL`), materialising a comparison as a value, a conditional expression, a post-increment used as a value — the code generator first saves on the real stack every scratch register that an outer expression still holds (`scratch[0..depth-1]`, `spillbelow()`), runs the operation using the fixed registers, moves the result to `scratch[depth]` and restores (`restorebelow()`). This is the same caller-saved discipline a function call follows. It is correct at any depth, costs one `PUSH`/`POP` per nested level, and is acceptable for a back-end that does not promise optimisation. Floating-point expressions have the equivalent pair `fspillbelow()`/`frestorebelow()`, implemented with `SUB RSP` and `MOVSD` because SSE registers cannot be pushed.

A classic pitfall, with a rule of its own: any path that invokes another expression evaluator (integer → float conversion, `va_arg` of a double inside an integer sum, a call nested inside a float expression) must protect the *outer* scratch set with the appropriate spill pair before calling it, because the inner evaluator uses fixed registers of its own.

## 6.3 Integer widths, promotions and conversions

Machine instructions exist in four widths (8, 16, 32, 64 bits) and the encoder selects the form from the type's size:

* **32/64**: the standard opcodes, with `REX.W` for 64.
* **16**: the *same* opcode as the 32-bit form, prefixed with `0x66` (operand-size override). The three shared encoders (`encregreg`, `encmem`, `encabs`) emit the prefix once, so every instruction inherits it.
* **8**: distinct opcodes — always exactly `opcode − 1` (`0x88`/`0x8A`/`0x00`/`0x28`/`0x38` for `0x89`/`0x8B`/`0x01`/`0x29`/`0x39`) — and a REX prefix is **always** emitted, even without `R8+`, so that register numbers 4–7 mean `SPL/BPL/SIL/DIL` and not the legacy `AH/CH/DH/BH`. This matters because `RDI` and `RSI` carry function arguments.

**Widening.** C's integral promotions insert explicit conversions. The back-end must implement each faithfully:

| From → to | Signed | Unsigned |
|---|---|---|
| 8 or 16 → 32 or 64 | `MOVSX` (`0F BE/BF`) | `MOVZX` (`0F B6/B7`) |
| 32 → 64 | `MOVSXD` (`0x63` with `REX.W`) | free — a 32-bit register write zero-extends into the upper half (an architectural guarantee) |
| narrowing / same width | no instruction (the consumer reads/writes at the right width) | same |

The "free" case is *only* true for 32→64 unsigned. Writing 8 or 16 bits of a register does **not** clear the rest of that register; an unsigned `byte`/`short` promotion that reused the free path would leave garbage in the upper bits whenever the destination register held something earlier. It passed tests accidentally as long as the register started clean; a test that deliberately dirties the register before the promotion is now part of the suite.

**Compound assignment to a narrow lvalue.** In `t->flags &= 7` where `flags` is a byte, the front-end wraps the lvalue in a promotion to `int` (`OCONV(OIND(…))`). The back-end unwraps the conversion to find the real l-value and its real storage width, performs the operation at the *promoted* width and stores only the low bytes: two's-complement arithmetic guarantees that the result equals that of a genuinely narrow operation, provided the promotion was done right (sign- or zero-extended according to the field's signedness).

## 6.4 Operators

**Add, subtract, multiply, bitwise.** `+ - * & | ^` compile to two-register operations (`ADD/SUB/IMUL/AND/OR/XOR` in the appropriate width) on `scratch[depth]` and `scratch[depth+1]`. Pointer arithmetic has been scaled by the front-end.

**Division and remainder.** `IDIV` divides the *fixed* pair `RDX:RAX` by an explicit divisor, yielding the quotient in `RAX` and remainder in `RDX`. The sequence is `CWD/CDQ/CQO` (sign-extend `RAX` into `RDX:RAX`) then `IDIV`. Because `scratch[0]` and `scratch[1]` are `Rax` and `Rcx`, the natural layout — dividend in `Rax`, divisor in `Rcx` — is what `IDIV` wants at depth 0; at other depths `spillbelow()` provides it. Compound `/=` and `%=` need the pointer of an `OIND` l-value outside `Rax/Rcx/Rdx` (all consumed), so `Rbx` holds it. Byte division (the `AX`/`AL` form of `IDIV`) is not implemented and is refused.

**Shifts.** The count must be in `CL` (`D3` group: `/4` SHL, `/5` SHR, `/7` SAR); `SAR` vs `SHR` follows the signedness of the *left* operand. Explicit `<<`/`>>` and the tree optimiser's rewrite of multiplications/divisions by powers of two arrive as different node kinds (`OLSH/ORSH` versus `OALSH/OARSH`) and are handled by one code path. For an l-value reached through a pointer, the current value goes in `Rdx` so that `Rcx` stays free for the count.

**Comparisons.** There is no `SETcc`. A comparison used as a *value* (`int ok = x >= y;`, `!x`) reuses the jump machinery to choose between loading `0` and `1`. Signed comparisons use the `SF≠OF`-based jumps; **unsigned** comparisons (which the type checker rewrites into the `OLO/OHI/OLOS/OHIS` node kinds) must use the carry-flag jumps `JB/JA/JBE/JAE` (`0F 82/83/86/87`); without them any unsigned comparison would silently be signed (`0-1` as `uint` is `0xffffffff`, greater than 1 unsigned and less than 1 signed). Floating comparisons use `UCOMISD`, which sets flags like an unsigned `CMP`, so the same unsigned jump family serves them.

**Short-circuit `&&`/`||`.** `jumpfalse(n, label)` and `jumptrue(n, label)` are the classic mutually recursive pair for generating jump code from boolean expressions (Aho–Ullman); they handle arbitrary nesting and preserve short-circuit evaluation even when the expression is used as a *value* (the value form reuses them to choose between two loads).

**Conditional `?:`.** As a statement, structurally an `if`. As a value, a branch that loads the selected sub-expression into the same register in both arms.

**Comma and assignment as values.** `(a, b)` runs the left side for effect and yields the right. An assignment used as a value (`a = b = c`, `while ((c = getc()) != EOF)`) performs the store and leaves the assigned value — in the type of the l-value — in `scratch[depth]`.

**Compound assignment and `++`/`--`.** One family covers `+= -= *= &= |= ^=`; the shifts and divisions have their own code because of fixed registers. As statements the result is discarded; as values the code returns the *new* value for the prefix forms and the *old* value for the postfix forms (the old value is kept in its own register while the new one is stored). An l-value `*p op= y` computes the pointer once and keeps it live rather than evaluating it twice.

**Discarded expressions.** A bare expression statement (`*p;`, `a+b;`, `((void)L, check(…))`) is evaluated through the general expression path and its value ignored, so that every side effect of every sub-expression still runs; `*p;` alone reads nothing.

## 6.5 Calls, the System V AMD64 convention

**Sender.** `docall()` classifies each argument by type into the INTEGER class (six registers `RDI RSI RDX RCX R8 R9`, which come from the table's `.ABI CALL_INT` list) or the SSE class (eight registers `XMM0–7`). The two classes count independently (`lua_pushnumber(L, x)`: a pointer then a `double` uses `RDI` and `XMM0`). Arguments are evaluated in order and pushed, then popped in reverse straight into their registers; no later evaluation can clobber an already loaded argument register, without needing a register allocator to prove it. Arguments beyond the sixth integer register are pushed on the stack **in reverse order** so the first stack argument lies at the lowest address (where a callee expects it); when the number of stack arguments is odd, one word of padding keeps `RSP` 16-byte aligned at the `CALL`, as the ABI requires; after the call the stack pointer is restored by subtracting a negated immediate. A call mixing integer overflow and floating-point arguments in the same call is refused.

**Return.** Integers and pointers in `RAX`; `double`/`float` in `XMM0`; `long double` in `st0`; a `_Complex long double` in `st0`/`st1`.

**Indirect calls and function addresses.** A callee that is not a plain name (a function-pointer parameter, a struct member) is evaluated to an address and called with `CALL r/m64`; the address is held in `R10`, a caller-saved register outside the argument list, pushed *last* and popped immediately, so that neither argument evaluation nor the pop sequence can clobber it. The name of a function used as a value (the type checker decays it to `&f`) is materialised with `LEA reg,[rip+label]` — the same rel32-from-label mechanism a call uses.

**Struct-by-value.** Aggregates of at most 16 bytes are classified per *eightbyte* as INTEGER or SSE and passed/returned in registers (`RAX:RDX`, `XMM0:XMM1`, or a mix); an aggregate of up to 8 bytes returns whole in `RAX` and behaves like a scalar. Aggregates larger than 16 bytes are class MEMORY: passed by copying onto the caller's stack; returned through a *hidden pointer* passed in `RDI` (and together with stack arguments when both occur). `return f(…)` forwards the hidden pointer. `gencopystruct()` handles the four sources of a struct-valued right-hand side (conditional, compound literal, call in each of the three ABI shapes, and a member extracted from a call result with no named destination, for which a stack slot is reserved on the spot); `pushstructarg()` unifies the passing of the same forms as arguments. Whole-aggregate assignment `a = b;` copies through computed addresses in chunks of 8/4/2/1 bytes without needing to know the fields. Aggregates with `long double` members of at most 16 bytes are not yet classified (Chapter 15).

**Receiver.** `spillparams()` spills register arguments into frame slots; a parameter of type `va_list` reserves 8 bytes (it is a pointer by decay), not 24.

## 6.6 Variadic functions

The System V convention for variadic callees is implemented in full because the native back-end has no system `<stdarg.h>` behind it to delegate to.

* **Prologue of a variadic function.** All six integer registers are stored into a fixed area at the top of the frame (the *register save area*) before the body can disturb them; the floating registers are stored too. The area is 176 bytes: 48 for the six general registers plus 128 for eight `XMM` slots of 16 bytes each (16 even though a `double` uses 8, because that is how the ABI reserves them). `gp_offset` starts at `8 × (number of named integer parameters)`.
* **`va_list`** is a 24-byte aggregate with the four fields `gp_offset` (u32 at +0), `fp_offset` (u32 at +4), `overflow_arg_area` (u64 at +8, initially `rbp+16`, the first stack-passed argument) and `reg_save_area` (u64 at +16).
* **`va_start`** initialises the four fields; **`va_arg(ap, T)`** is real control flow: it compares `gp_offset` (or `fp_offset`) with the limit (48 for integers; 176 for floats), and either reads from `reg_save_area + offset` and advances the offset (8 for an integer, 16 for a float), or reads from `overflow_arg_area` and advances *that* by 8. Every slot is an eightbyte; the width of `T` only decides how many of its 8 bytes are read. **`va_copy`** copies the 24 bytes; reading through the copy does not advance the original.
* **`...`** in a parameter list arrives as a bare `OVARARG` marker (never type-checked) — distinct from the pointer node the front-end builds for a body-less prototype.
* `va_list` as a parameter decays to a pointer: `spillparams()` reserves 8 bytes and the received register already holds the pointer; a local `va_list` decays to its own address whenever it is read.

## 6.7 Floating point

**SSE2 for `float` and `double`.** `Xmm0–Xmm7` form a separate register file; `AMOVSD` loads/stores/moves, `ADDSD/SUBSD/MULSD/DIVSD` do arithmetic, `UCOMISD` compares, `CVTSI2SD`/`CVTTSD2SI` convert between integer and floating. An x86-64 instruction cannot load an immediate into an `XMM` register, so every floating literal lives in memory (a named synthetic datum, `floataddr()`) and is loaded from there. In C mode the 32-bit `float` uses the `SS` instruction forms; a `float` passed through `...` is promoted to `double`.

**A separate evaluator.** `gen_fexpr()` is a *separate function* from `gen_expr()`, not a case inside it. The two use different register files (`fscratch[]` versus `scratch[]`); an integer return value cannot say "this is an XMM index", so mixing would encode wrongly instead of failing. Every call site that must know a sub-expression is floating checks `->t->type` and picks the evaluator. Deep floating expressions are ordered by Sethi–Ullman numbering to keep register demand within the eight XMM registers.

**Semantics.** Truthiness of `if (x)` on a floating value is *not equal to zero*: `-0.0` is false and NaN is true; division by zero in constant folding follows IEEE; increments, assignment as a value, `?:` as a value, the comma operator and same-type casts are all handled by the floating evaluator (a same-type cast is a no-op).

**`long double`** is the 80-bit x87 extended format, the real System V type, so that the C library compiles unmodified and interoperates with `gcc`-compiled code: arithmetic, conversions, comparisons, `++/--` and compound assignments, return in `st0`, arguments in 16-byte-aligned memory, globals and static tables, literals with a 64-bit mantissa (`strtold`), and constant folding in extended precision.

**Complex.** `float`, `double` and `long double` complex numbers are aggregates of two reals; their operators and conversions are lowered to the component operations; classification follows the aggregate rules above.

## 6.8 Control flow

**Labels and jumps.** `six_encode()` uses two passes. Every `JMP`/`Jcc` uses the fixed `rel32` size, so the offset of every instruction is known before jump targets are resolved, forward or backward. A label with no definition in the file is legitimate only if declared external: the jump is encoded with a zero displacement and a relocation.

**`switch`.** The body is an `OLIST` chain whose *leaves* are `OCASE`/`ODEFAULT` nodes, each with its own statements. `collectcases()` walks that shape in a first pass to assign a label per case; a linear compare-and-branch chain is emitted (no jump table yet); then a second pass emits each label followed by the statements of its case — with no branch between one case and the next, so fallthrough is free. The case table is a local parameter, so a `switch` nested in a `case` body has its own. Each case value is a real expression (an enumerator, not only a literal). At least 128 cases per `switch` are supported (256 in the Z80 back-end).

**`break`/`continue`.** A stack of frames (`nest[]`) has one entry per loop or switch. `continue` searches only frames with a continue label (a switch's is absent), so it always targets the nearest *loop*. In a `do … while`, `continue` must jump to the *test*, not the top; in a `for`, to the *increment*. `break N`/`continue N` are supported for `N = 1`.

**`goto`.** Label names map lazily to label ids at first use, in a per-function table, so a forward `goto` and a backward one behave alike; labels have function scope.

**Bitfields** (`OBITF`) are read with a shift and mask; written by read-modify-write with the mask, preserving neighbours.

## 6.9 Inline assembly

The front-end parses the GNU syntax (`asm volatile (template : outputs : inputs : clobbers)`, the `::` shorthand, named operands `[name]`, `register T v __asm__("r10")`). `asmlower` in the back-end supports the constraints `a b c d S D r m i`, digit constraints (tying an input to an output), `t`/`u` (x87 stack) and `x` (an SSE register) and `N` (an unsigned 8-bit immediate). The template is assembled by the same table-driven assembler as everything else, accepting AT&T syntax (`%reg`, `$imm`, `disp(base,idx,scale)`, `%fs:` segment overrides, size suffixes), the `lock` prefix, `cmpxchg/xchg/xadd/inc/dec/bsf/bsr/pause/hlt/mfence`, `in/out/ins/outs` and the x87 and SSE instructions the C library needs. The exact templates of the C library's atomics, syscall stubs, thread-pointer access and `math/x86_64` routines execute correctly. Because RISC-V and Z80 use the shared assembler, they inherit inline assembly through their own tables.

## 6.10 Data, globals and initialisers

**Layout.** In a standalone executable a second `PT_LOAD` segment (read+write) at a fixed base holds data. The whole layout is decided *before* any instruction is encoded (one translation unit), so the final absolute address of every global is a known constant when the referencing instruction is assembled; the addressing form `Dabs` (`[disp32]`, no base) resolves reads and writes. The layout functions are lazy and idempotent, so a function defined before the textual declaration of a global it uses works.

**Initialisers.** `writeinit()` writes a global's initial value directly into the data image and recurses into nested brace lists (struct of arrays of structs, sparse arrays); an unsized array takes its size from the element count; a string initialiser of `char a[] = "…";` copies the bytes into the array, whereas `char *p = "…";` stores the *address* of the literal; zero fill of the rest comes free from the zeroed image. A global `struct`/`union`/`adt` variable with or without initialiser reserves its full size. Elements of an initialiser list may be constants, string literals, the address of another named global, the address of an element of a global array (`&arr[i]`: a symbol plus an addend), a bare reference to a whole array (implicit decay) or the address of a function.

**Addresses and relocations in objects.** The address of a datum defined in the same file can be embedded as an immediate only if that file is the *first* in the link (otherwise the linker shifts its data by a non-zero base). The compiler therefore takes the address as a symbol plus relocation whenever the output is an object (`nativeobjmode`, known before parsing): `dataref()` for code operands (the instruction carries `.sym` instead of a value) and `queuedatareloc()` for data bytes written into the image. The address of a *function* stored in a data slot is a code address, known only after encoding; for a standalone executable it is resolved directly after encoding from the label offsets plus the ELF header size; for an object it becomes a 64-bit absolute relocation.

**Exports.** A definition is exported if its linkage is global or external; only `intern` (C `static`) is file-local. A redundant `extern` on a definition still exports. External variables are reached through a symbolic relocation (`Dabs` with a symbol).

## 6.11 Implementation limits

The generators use fixed-size tables, sized for large real programs: functions per translation unit 4096; code buffer 1 MiB; relocations 4096; labels 65536; assembler statements 2¹⁸ (a single suckless-style amalgamation compiles to about 197 500 statements); switch cases 128 (256 in the Z80 back-end). Exceeding a table gives a diagnostic, never silent truncation.

## 6.12 A note on defects that the design has to guard against

Three families of defect are typical of a code generator, and the design carries a rule for each: (1) *implicit ranges* — an immediate must be checked against the union of the signed and unsigned ranges of the target width before a narrow form is chosen (otherwise a 64-bit constant can match the 32-bit form and silently become −1), and the parse of `LLONG_MIN` must negate the magnitude in unsigned arithmetic; (2) *register hygiene* — the fixed-register operations and nested evaluators of Section 6.2; (3) *authoritative facts* — Section 5.8.
