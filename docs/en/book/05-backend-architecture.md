# Part III — Code generation

# Chapter 5. Back-end architecture and the retargeting boundary

The back-ends translate the program into an executable form. The C99 back-end still reads the type-checked AST; the native back-ends read only the Alef IR produced by the middle-end (Chapter 4A). This chapter describes how they are organised and — more importantly — where the line between shared and target-specific code is drawn, because that line is what makes the toolchain retargetable.

## 5.1 Two families of back-end

**The C99 back-end** (`cemit.c`, with hooks in `codegen_c.c`) re-emits the program as C99 which the system compiler compiles. Scalar types, pointers, arrays, `aggr`/`union`/`adt` (emitted as opaque byte blobs, because the front-end has already reduced every member access to byte arithmetic), tuples, all control flow including the iterator `::`, `proc`/`task`/`chan`, `alt`, `par`, guarded blocks, `zerox`, polymorphic ADTs, `check`/`rescue`/`raise` are supported. It calls into `libalef` for concurrency (Chapter 11). It exists so the whole language runs wherever a C compiler exists. Remaining documented limits include `become` on this route and static initialisers more complex than a scalar constant.

**The native back-ends** generate machine code. They are the subject of this Part. There is one per architecture, each in its own directory `alef-cc/backend/<arch>/`.

## 5.2 The retargeting boundary

The organising rule is stated as a contract:

> Adding an architecture may require a new backend directory — that is expected. What must not happen is duplicating what is genuinely shared: the whole parser and type checker, the target-query layer, the machine-description layer, the assembler, the linker and the object formats.

The shared and specific parts are:

| Shared by all targets | Specific to a target |
|---|---|
| lexer, parser, type checker, AST rewriting (`alef-cc/frontend/`) | instruction selection, register model, calling-convention lowering (`alef-cc/backend/<arch>/`) |
| lowering to the Alef IR and its verifier (`alef-cc/middle/`, Chapter 4A) | (nothing: the IR is target-neutral) |
| `isa/isa_target.[ch]` — queries over the architecture table | the architecture table itself (`isa/tables/<arch>.tab`) |
| `target/` — target resolution (`Target` = Arch + ABI + Platform) and the C data model (`TargetInfo`) | the entries describing the new Arch/ABI/Platform |
| `alef-as` (generic table-driven encoder), `alef-ld`, `objfmt/` (object and executable formats by *format*, never by CPU) | target-specific runtime pieces (soft-float, startup: `runtime/`) |
| `libc/sources.mk`, `libc/src/` — portable algorithms | `libc/config/<arch>.mk`, `libc/platforms/<platform>/` |

Two rules keep the shared modules shared:

1. No shared module contains an `if (arch == X)` or a `switch (arch)`; if a shared module needs to know something about the target, that fact is a field of the architecture table (for instance the ELF machine number `.ELFMACHINE`, consumed by the linker through the `Target` layer rather than by a name test).
2. Inside `alef-cc/backend/<arch>/` architecture-specific code is the *point*, not a leak.

A design alternative worth discussing: a single dispatcher file with an operator-to-mnemonic table parameterised by target. It looks attractive, but it does not hold up. A second architecture shows that instruction selection is where architectures differ *most* (register model, pointer width, calling convention, availability of addressing modes), and that a `switch(arch)` inside one file is less clear than one file per architecture. The shared infrastructure that genuinely earns its keep is the *IR* (Chapter 4A), the *query* layer (`Target`, `IsaTarget`) and the *data-model* layer (`TargetInfo`), not the selection logic. Should a genuinely repetitive one-to-one pattern ever appear across two real backends, promoting it to a shared mechanism is a new decision to be taken on new evidence.

## 5.3 The backend interface

`alef-cc/backend/backend.h` is the only contract between the middle-end and the back-ends. Each back-end defines one `const Backend` descriptor: `irfunc` (generate one IR function), `irglobal` (emit one global), `finish` (write the object), `print` (write assembly text) and the optional `irsupports` and `toplevelasm`. Everything crosses the boundary as IR together with a `CompilationContext` (target, data model, code-generation options); a back-end never sees the AST. The registry `alef-cc/backend/backend.c` is the only file that knows which back-ends a given build contains. The front-end never includes an architecture header or calls an architecture function directly (`make test-architecture` enforces it).

The target is selected at the driver (`--target=<product>`, or `-march`/`-mcpu`/`-mabi`) and resolved once, by `target_resolve()` in `target/target.c`, into a `Target`: an *Arch* (the ISA), an *ABI* (which selects the data model) and a *Platform* (Linux, CP/M, bare metal), plus named *capabilities* (`concurrency_runtime`, `elf`, `raw_binary`, `hosted`, `freestanding`, …). Decisions are taken from those capabilities, never from a test such as `arch == x86_64`. The back-end then loads the ISA description of the Arch (`target_load()` in `isa/isa_target.c`, an `IsaTarget`), which packages the `TabArchInfo` (word size, endianness, instruction alignment, stack alignment, red zone, ELF machine), the register table and the named ABI register lists declared in `isa/tables/<arch>.tab`. A defect worth remembering explains the discipline: at one point the driver dropped the target at the C-compilation step, generated amd64 code through a literal `target_load("x86_64")` and only afterwards handed the object to a Z80 linker — silent corruption of the instruction set. The target is now threaded through every stage, and a target whose lowering is incomplete is refused explicitly rather than mis-generated.

## 5.4 Two ways to reach machine code

| | Direct encoding | Textual assembly |
|---|---|---|
| Used by | amd64 (`six_encode()`/`asm6.c`) | RISC-V, Z80; also amd64 with `-S` |
| Selection emits | encoded bytes into a buffer | assembly text |
| Encoder | hand-written (`asm6.c`) | `alef-as`, driven by `isa/tables/<arch>.tab` |
| Cost | none extra | a process/library boundary and a text round trip |
| Benefit | speed; the oldest, most-tested path | a new architecture needs a table, not an encoder |

For amd64 both routes exist so that they can be checked against each other. The assembler is also linked into the compiler as a library (`alef-as/asmlib.c`), so `-S` text remains available without a second encoder, and inline assembly (Section 6.9) is encoded by the same table.

**Equivalence measurement.** How do you prove that two routes generate equivalent code? The two amd64 routes are compared with four criteria: *semantic parity* (identical exit status through both routes for every native test program), *external parity* (large real programs built through the text route behave identically, including their own test suites), *object parity* (equivalent symbols, sections and relocations between the two objects) and *byte parity* (identical bytes where an encoding has a unique canonical form). Object and byte parity are, by design, not byte-for-byte identical: the differences fall into two benign classes — the assembler records a local symbol for every label (the direct encoder resolves internal labels in memory) and does not pad data slots the way the direct encoder does; and the table's `mov reg,imm` uses the general `C7 /0` form (one byte longer than the short `B8+r` form) and symbol references are RIP-relative rather than absolute — all instruction-length differences that cascade through offsets without changing meaning. A permanent gate also compares status, stdout, stderr, and a persistent file effect across 14 program pairs. The text route costs a little more compile time than direct encoding (it formats and re-parses text); `make measure-process-overhead` reports the ratio without treating machine load as a correctness failure. Chapter 14 discusses the method.

## 5.5 The data model

`target/target_info.[ch]` defines the C data model — size and alignment of `char`, `short`, `int`, `long`, pointers, `size_t`, channels and floating types, endianness and the signedness of `char` — as an immutable `TargetInfo`, selected by the target's ABI rather than hard-coded as LP64. The data model is a property of the ABI, not of the ISA: two ABIs of the same architecture may expose different `TargetInfo`s. This is what allows a Z80 with 8-bit registers and 16-bit pointers to be a legitimate target: there `char = 1`, `short = int = pointer = 2` and `lint = 8`. The data model is independent of the ISA width; an "8-bit CPU with a 16-bit pointer" and an "ILP32" machine are both expressible. The accepted widths are 8, 16, 32 and 64 bits, with `CHAR_BIT` always 8.

## 5.6 Consuming the architecture table

The table is the source of truth for word width, alignment, registers, ABI register lists, relocations and encodings. The compiler consumes it where it has a use: the integer argument registers of the amd64 back-end come from the `.ABI CALL_INT` list; the stack frame is rounded up to the table's `.STACKALIGN`. Two fields are deliberately *not* consumed yet (`.REDZONE`, `.WORDSIZE`) because no logic in the back-ends depends on them (there is no leaf-function red-zone optimisation, and word size is implicit in the `long`/pointer types); inventing an artificial use merely to "consume the field" was rejected. The floating-point argument registers (XMM0–7) are also still selected by the back-end rather than by `.ABI CALL_FLOAT`, because in the register table their array positions do not equal their encodings the way the sixteen 64-bit general registers do (the table declares those first, in encoding order, so that an array index equals the hardware register number and can be used directly as an operand).

## 5.7 Driver routing

The driver dispatches by the *target*, not by an architecture name test: any architecture other than the native-encoding one takes the route "compiler emits text; `alef-as` encodes". For a target with no dynamic runtime — Z80, bare-metal — the driver omits the dynamic-link recipe (`-d` and the runtime shared object) that is appropriate only where a dynamic loader exists. `--target=<arch>-<vendor>-<os>-<abi>` (an LLVM/GCC-style triple) is only an alternative spelling of `-march/-mcpu/-mabi`: the vendor and OS fields are parsed and discarded (an OS of `none` or `elf` implies `-ffreestanding`), the ABI field is optional. `-march`, `-mcpu` and `-mabi` are forwarded to the assembler and — importantly — to the linker; forgetting the linker once produced an ELF whose header declared x86-64 while containing RISC-V machine code. `-mcpu` selects a processor of a table that declares several (`.CPU` records, Section 8.7); in the Z80 family each processor is a separate architecture, so `-mcpu=r800` alone selects the R800 and `-march=z80 -mcpu=r800` is an error that points to `-march=r800`. `alefc --target=x86_64-linux-gnu` and `alefc -march=x86_64` produce byte-identical executables.

## 5.8 Principles for code generators

Three principles recur in all back-ends and are worth stating once:

1. **Fail loudly, never generate wrong code.** A construct a back-end does not implement ends in `fatal()` with a message, never in silently wrong output. (The corollary applies to the compiler as a whole: it must never crash on any input.)
2. **Decide from the authoritative record.** Whether an object is a local is decided from its `Tinfo`; whether a symbol is exported from its declared linkage; the size of an object from its declared type — never from a node that an earlier rewrite has narrowed.
3. **Instruction selection is separable from encoding.** Selection is where correctness is hard-won (register pressure, ABI classification, promotion rules); encoding is mechanical. Keeping them separable is what allows the encoder to be replaced by a table.

## 5.9 Adding a back-end to the build

Which back-ends a build contains is decided by the product descriptors `products/<product>.mk` (selected with `make ALEF_TARGETS=…`; all by default), which define the `ALEF_ARCH_*` macros that `backend.c` tests. A new back-end must be added to *both* build recipes: the bootstrap build and the self-hosted build. Omitting the second leaves the self-hosted compiler with an undefined-symbol link error even though the first build passes; the recipe for each back-end is deliberately parallel so that the omission is visible.
