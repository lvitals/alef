# Part IV — Assembling, objects and linking

# Chapter 8. Architecture description tables (`.tab`)

The table compiler is `tools/tab2c/`; the tables are consumed by `alef-as`, `alef-ld` and the compiler's target layer (`isa/isa_target.[ch]`).

## 8.1 Why a table file

The assembler's job is mechanical: given a mnemonic and a set of operands, find the one matching encoding rule and emit bytes (plus possibly a relocation). Nothing in that logic is architecture-specific — the lookup, the ModRM/REX bit-packing, the RISC-V field shuffling and the relocation bookkeeping are one small piece of hand-written C (`alef-as`'s `encode.c`, not generated). What is architecture-specific is *data*: which mnemonics exist, what bytes/fields they encode to, which registers exist and what role they play in the ABI. `.tab` describes that data and `tab2c` compiles it to a `static const` C table. This is the same split TASM uses (`tasm/rules.c` is the hand-written interpreter, `tasm/tables/*.tab` is data), but compiled ahead of time rather than parsed at assembler run time, and typed instead of positional-column so it scales to instruction sets TASM was never designed for: variable-length x86-64 (REX/ModRM/SIB) and fixed-width RISC-V field encoding — genuinely two different *shapes* of encoding, both covered below (and Z80, which needed a third mechanism, `/f`).

## 8.2 File structure

- Comments: a line whose first non-blank character is `;` or `#`. Blank lines are ignored.
- Every other line is a **directive** (`.NAME ...`) or an **instruction record** (`.INSTR ...`, technically also a directive, treated separately because it is the bulk of the file and has its own sub-grammar).
- Directives are processed strictly in file order. A `.REG`/`.ABI`/`.RELOC`/`.FORMAT`/`.CLASS` referenced by name in a later `.INSTR` must appear *before* it: `tab2c` is a deliberate single forward pass (no backpatching, no second pass).
- Fields are whitespace-separated tokens; no token may contain whitespace. This keeps `tab2c`'s tokenizer a plain `strtok`-style splitter with no quoting machinery, except for the literal `""` empty-operand marker.

## 8.3 Header directives

```
.ARCH        x86_64      ; free-form name; becomes part of generated symbol names
.ENDIAN      little      ; little | big
.WORDSIZE    8           ; native GPR / pointer width, bytes
.INSNALIGN   1           ; 1 for x86_64 (byte-aligned), 4 for RISC-V (fixed word)
.STACKALIGN  16          ; bytes; required SP alignment at a call/jal boundary
.REDZONE     128         ; bytes below SP a leaf function may use without adjusting SP (0 if none)
.ELFMACHINE  62          ; ELF e_machine value; 0 when the target does not emit ELF
.ENCSTYLE    bytes       ; bytes | fields — see 8.8
```

All eight are required, in any order, before the first `.REG`/`.INSTR`. `tab2c` emits them verbatim into a `TabArchInfo` struct (`isa/tab_runtime.h`) so common tools consume stack alignment and ELF machine identity without hardcoding them per architecture.

## 8.4 Registers — `.REG`

```
.REG <name> <class> <enc> <size> [flag ...]
```

- `name` — assembly-syntax name (`rax`, `x10`, `xmm3`). Case as written; `alef-as` lowercases source text before lookup, so table authors write lowercase.
- `class` — free-form register-file tag (`GPR`, `XMM`, `RVGPR`). Two operands must share a `class` to be interchangeable in an `ARGS` slot; `tab2c` does not interpret it beyond grouping/validation.
- `enc` — the machine encoding number: x86-64's 4-bit ModRM/REX field (0–15), RISC-V's 5-bit field (0–31). This is the number that lands in the instruction bytes/fields. The project treats "register number IS encoding" as the natural representation (compare `six.h`'s register enum).
- `size` — width in bytes (8 for `rax`; 4 for `w0`-style 32-bit aliases if ever added; 8 for `xmm*`, since SSE use was scalar-double only at the time).
- `flag`s (zero or more): `caller` (caller-saved), `callee` (callee-saved), `sp` (this is the stack pointer), `fp` (frame pointer), `ext` (needs an encoding-extension bit — x86-64 R8–R15 need REX.B/R/X; RISC-V never sets it because its 5-bit field reaches all 32 registers without a prefix).

```
.REG rax GPR 0 8 caller
.REG rcx GPR 1 8 caller
.REG rdx GPR 2 8 caller
.REG rbx GPR 3 8 callee
.REG rsp GPR 4 8 callee sp
.REG rbp GPR 5 8 callee fp
.REG rsi GPR 6 8 caller
.REG rdi GPR 7 8 caller
.REG r8  GPR 8 8 caller ext
.REG r9  GPR 9 8 caller ext
```

(The numbering matches `six.h`'s `Rax..R15` exactly, on purpose: the amd64 back-end's selection logic — the part with hard-won correctness — can then be re-targeted from direct encoding to assembly text without renumbering anything, and byte-identical output between the two routes is the acceptance test, Section 5.4.)

## 8.5 ABI register lists — `.ABI`

```
.ABI <listname> <reg> [<reg> ...]
```

Named, ordered lists of already-declared `.REG` names: argument-passing order, syscall order, return-value order. `tab2c` only resolves each name to its `.REG` index; an unknown name is a hard build-time error (instead of surfacing at the first `alef-as` run against real code).

```
.ABI CALL_INT   rdi rsi rdx rcx r8 r9
.ABI CALL_FLOAT xmm0 xmm1 xmm2 xmm3 xmm4 xmm5 xmm6 xmm7
.ABI SYSCALL    rax rdi rsi rdx r10 r8 r9
.ABI RET_INT    rax rdx
```

## 8.6 Relocation types — `.RELOC`

```
.RELOC <name> size=<bytes> pcrel=<0|1>
```

`name` should be the real ELF constant name (`R_X86_64_PC32`, `R_X86_64_64`, `R_RISCV_CALL_PLT`, …) so the object/ELF writer maps it straight through without a second translation table. `size` is how many bytes of the instruction stream get patched at link time; `pcrel` says whether the patched value is relative to the end of the patched field (`1`) or absolute (`0`).

```
.RELOC R_X86_64_PC32  size=4 pcrel=1
.RELOC R_X86_64_32    size=4 pcrel=0
.RELOC R_X86_64_64    size=8 pcrel=0
```

## 8.7 Instruction classes — `.CLASS` (optional)

Kept from TASM's `CLASS` field / `-x` option: a table can describe more than the assembler enables by default (for example SSE4 versus baseline SSE2), and `alef-as -x<mask>` can pick.

```
.CLASS base=0x01
.CLASS sse2=0x02
```

Explicit bit values are optional. Any class name used in an `.INSTR`'s `CLASS=` field that was never declared gets the next free bit auto-assigned, in first-use order; every instruction defaults to class `base` if `CLASS=` is omitted.

### Processors — `.CPU` (optional)

A table that describes one processor of a family names, with `.CPU`, the instruction classes that processor executes. The generated table keeps only the records of those classes, so a processor never carries an inherited instruction it does not run (the R800 inherits the Z80's table but not its undocumented forms).

```
.CLASS i8080=0x1
.CLASS z80=0x2
.CPU z80 classes=i8080,z80
```

The classes named must already be declared with `.CLASS`; the `.CPU` named after the table's `.ARCH` is the one that applies, and `tab2c` rejects an instruction whose class no `.CPU` executes.

### Per-processor files — `.INCLUDE` (optional)

TASM keeps one table file per processor (`tasm85.tab`, `tasm80.tab`). A processor family does the same here: every processor has its own `.tab`, and every `.tab` is an architecture of its own (`-march=8080`, `-march=ez80`, ...). A processor's table names itself with `.ARCH`, then includes the table of the processor it historically descends from and stays compatible with, then adds its own registers, classes, `.CPU` and instructions:

```
; z80.tab
.ARCH z80
.INCLUDE 8080.tab
.CLASS z80=0x2
.CPU z80 classes=i8080,z80
.INSTR djnz rel8 10 cb CLASS=z80
```

The Z80 family: `8080.tab` is the root (header, base registers, relocations); `z80.tab` includes it; `z180.tab`, `r800.tab` and `z280.tab` include `z80.tab`; `ez80.tab` includes `z180.tab`. The path is relative to the including file. An ancestor's own `.ARCH` is ignored; its other header directives are the family's. A file is read once however often it is reached, and its records keep their place, so a parent's records come first in the "first match wins" order. Registers a processor declares are names for it and its descendants only; one that would take a common name away from user symbols (the eZ80's `I`, `MB`) gets its own mnemonic instead.

## 8.8 The two (three) encoding styles

x86-64 is a variable-length byte-stream ISA (prefixes, opcode bytes, optional ModRM/SIB, optional immediate) — instructions naturally describe as "emit these bytes in this order, some computed from operands." RISC-V is a fixed-width bit-field ISA (every instruction is exactly 32 bits, split into named fields whose meaning is fixed by one of six base formats) — instructions naturally describe as "these fields get these values." Forcing one shape onto the other yields either an unreadable x86 table (REX/ModRM pretended to be "just fields") or an unreadable RISC-V table (an I-type instruction pretended to be "a sequence of bytes", losing the fact that `imm[11:0]` does not start on a byte boundary). One directive therefore picks the shape per file, set once near the top (`.ENCSTYLE bytes|fields`), applying to every `.INSTR` in the file.

### 8.8.1 `bytes` style (x86-64 and friends)

The `ENCODING` field of `.INSTR` is a whitespace-separated token list, emitted left to right:

| Token | Meaning |
|---|---|
| `XX` (2 hex digits) | Literal byte (prefix or opcode) |
| `REX.W` | Force a REX prefix with `W=1` (64-bit operand size) |
| `REX?` | Emit a REX prefix, `W=0`, only if required (an `ext` register is used) |
| `REX8` | Force a REX prefix, `W=0`, **unconditionally**. Real x86-64 quirk: encoding 4–7 in an 8-bit ModRM operand means `AH`/`CH`/`DH`/`BH` when no REX byte is present, but `SPL`/`BPL`/`SIL`/`DIL` once any REX byte is present (even all-zero). Every `reg8` record needs this, not `REX?`, even when no `ext` register is involved |
| `+rb` / `+rw` / `+rd` / `+rq` (optionally `=N`, default operand 1) | Fold operand `N`'s low 3 encoding bits into the *previous* literal opcode byte; its high bit (if `ext`) goes to REX.B |
| `/r=N,M` | ModRM byte: `reg` field = operand `N`'s encoding, `rm` field = operand `M` (register-direct or memory) |
| `/0` … `/7` (optionally `:M`, default operand 1) | ModRM byte with a **fixed** `reg`-field digit (the classic "opcode extension" form) and `rm` field = operand `M` |
| `/rip=N` | ModRM byte: `reg` = operand `N`'s encoding, `rm` **fixed** at `101` with `mod=00` — x86-64's RIP-relative form. There is no second operand to look up (unlike `/r=N,M`); pair it with an ordinary `cd` token in the same record for the displacement, which is mechanically identical to a jump/call rel32 |
| `ib` / `iw` / `id` / `iq` (optionally `=N`, default: the last operand) | Immediate of 1/2/4/8 bytes, sign-extended from operand `N` |
| `cb` / `cd` (optionally `=N`, default: the last operand) | PC-relative displacement (1 or 4 bytes) to the label/symbol in operand `N` — resolved locally, or turned into the record's declared `RELOC=` if the target is external |
| `/f=N:W@S` | Fold operand `N`'s low `W` bits into the *previous* literal byte at bit offset `S` from that byte's LSB (`S+W` must fit in 8 bits). Added for Z80 (`isa/tables/z80.tab`), which has no ModRM equivalent: most opcodes embed one or two 3-bit register/bit-number fields directly in a literal opcode byte (`LD r,r'` = `01DDDSSS`, dst in bits 5:3 and src in bits 2:0 of the same byte — two `/f` tokens in one record at different shifts). Generic over what fills the field: a register operand contributes its `enc` (same convention as `+r`), a plain immediate contributes its literal value (Z80's `BIT`/`RES`/`SET` fold a bit number 0–7 this way). Distinct from `+r`: `+r` is fixed at the low 3 bits and only one field per record; `/f` allows arbitrary shift and multiple fields per byte |

`tab2c` validates every `=N`/`=M` operand index against the record's own `ARGS` operand count and rejects the table at build time if out of range.

```
.INSTR mov  reg64,reg64  REX.W /r=2,1                    CLASS=base
.INSTR mov  reg64,imm32  REX.W C7 /0 id                   CLASS=base
.INSTR add  reg64,reg64  REX.W 01 /r=2,1                   CLASS=base
.INSTR call rel32        E8 cd                             CLASS=base RELOC=R_X86_64_PC32@1
.INSTR syscall ""        0F 05                             CLASS=base
```

(The original document notes this snippet is illustrative of token shape only; the actual bytes are in `isa/tables/x86_64.tab`.)

### 8.8.2 `fields` style (RISC-V and friends)

First declare each base format once:

```
.FORMAT R bits=32 layout=funct7:7 rs2:5 rs1:5 funct3:3 rd:5 opcode:7
.FORMAT I bits=32 layout=imm:12 rs1:5 funct3:3 rd:5 opcode:7
.FORMAT S bits=32 layout=imm_hi:7 rs2:5 rs1:5 funct3:3 imm_lo:5 opcode:7
.FORMAT B bits=32 layout=imm_hi:7 rs2:5 rs1:5 funct3:3 imm_lo:5 opcode:7
.FORMAT U bits=32 layout=imm:20 rd:5 opcode:7
.FORMAT J bits=32 layout=imm:20 rd:5 opcode:7
```

`layout` lists fields **MSB first**, `name:width-in-bits`, and must sum to `bits`. The real immediate bit-shuffle of S/B/U/J (RISC-V splits and reorders immediate bits across the word; for example B-type `imm[12]` lands in the sign bit, not next to `imm[11:1]`) is **not** described here: it is a fixed, spec-defined shuffle per format name, implemented once in `alef-as`'s hand-written encoder (the same way `six.h`'s `AMOVSXD` note treats "a real, fixed shape" as something to hardcode rather than parametrise). `tab2c` only carries the format *name* through.

Each `.INSTR`'s `ENCODING` is then `field=value` pairs plus a mandatory `FORMAT=<name>`:

```
.INSTR addi  rd,rs1,imm12 FORMAT=I opcode=0010011 funct3=000
.INSTR add   rd,rs1,rs2   FORMAT=R opcode=0110011 funct3=000 funct7=0000000
.INSTR jalr  rd,rs1,imm12 FORMAT=I opcode=1100111 funct3=000
.INSTR ecall ""           FORMAT=I opcode=1110011 funct3=000 rs1=00000 rd=00000 imm=000000000000
```

A field's value is either a **literal** bit pattern (only `0`/`1` characters; width checked at build time against the `.FORMAT`'s declared width for that field) or an **operand reference** `%N` (1-based index into `ARGS`). `tab2c` binds `%N` to `rd`/`rs1`/`rs2`/`imm`/`shamt` by the field's *name*, so `rd=%1` means "operand 1 fills the `rd` field." A `.FORMAT` field never set by an `.INSTR` record and not an operand reference is a build-time error (every bit of a fixed-width instruction must come from somewhere).

## 8.9 `ARGS` — what an instruction record matches

`ARGS` is a comma-separated list of operand-role tokens, or the literal `""` for zero operands — e.g. `reg64,reg64`, `reg64,imm32`, `rd,rs1,imm12`. **`tab2c` treats these as opaque strings**: it splits on commas to get an operand *count* (for validating `ENCODING`'s `=N` indices) and stores the tokens verbatim for `alef-as`'s own line parser to interpret against real source syntax. This is a deliberate scope cut: mapping real assembly surface syntax (`mov rax, [rbp-8]`, `ld a0, 8(sp)`) to this logical operand list is a parsing concern belonging to `alef-as`, not to a data-only table compiler (the same reasoning as TASM's `*` wildcard being interpreted by `tasm/parse.c`, not by the table).

## 8.10 Complete `.INSTR` grammar

```
.INSTR <mnemonic> <ARGS> <ENCODING...> [CLASS=<name>] [RELOC=<name>@<operand-index>]
```

- `mnemonic` — lowercase; matched case-insensitively by `alef-as` (source text is lowercased before lookup).
- Several `.INSTR` records may share a mnemonic (different `ARGS` — different addressing modes/operand shapes). **Order matters**: as in TASM, the first matching record wins, so a more specific `ARGS` pattern (for example one requiring an immediate) must precede a more general one it would otherwise be shadowed by.
- `RELOC=<name>@<N>` is optional and only meaningful alongside a `cb`/`cd`/`id`/`iq` (bytes style) or an `imm` field (fields style) referencing operand `N`: when that operand is an unresolved external symbol at assemble time, `alef-as` emits a relocation of the named type instead of failing.

## 8.11 Worked examples

`isa/tables/x86_64.tab` (byte-stream style: the subset that `six.h`/`asm6.c` hand-encode, extended with `in`/`out`/`ins`/`outs`, x87 and SSE instructions, `lock` forms and every instruction used by the 30 x86-64 assembly files of the C library) and `isa/tables/riscv64.tab` (field style; the RV64I core plus the M extension operations the back-end uses). `isa/tables/z80.tab` uses the `/f` token.

## 8.12 What `tab2c` checks

Beyond turning text into C literals, `tab2c` rejects at build time, with `file:line` diagnostics and a non-zero exit — and deliberately **never writes a partial/corrupt `.h`** on error:

- a directive referencing an undeclared `.REG`/`.ABI`/`.RELOC`/`.FORMAT`/`.CLASS` name;
- an `ENCODING` operand index (`=N`, `%N`) outside `1..nargs` for that record's own `ARGS`;
- (fields style) a field literal whose bit width exceeds the `.FORMAT`'s declared width for that field, and a `.FORMAT` field left unbound by an `.INSTR` record;
- any directive appearing before the required header block (`.ARCH`/`.ENDIAN`/`.WORDSIZE`/`.INSNALIGN`/`.STACKALIGN`/`.REDZONE`/`.ELFMACHINE`/`.ENCSTYLE`) is complete.

The payoff of compiling tables ahead of time rather than parsing them at assembler run time (as TASM does): each of these mistakes is caught once, at `make` time, against every architecture's table at once — not the first time a `.s` file happens to exercise the broken record.

Related build check: `isa/check_six_coverage.sh` (`make check-six-coverage`, part of `make test`) keeps `isa/tables/x86_64.tab` from silently drifting out of sync with the real opcode set in `alef-cc/backend/amd64/six.h`.

**Coverage measurement.** The script extracts the opcode enumeration of `six.h`, keeps an explicit map from each opcode to its mnemonic (or an `EXEMPT` tag with the reason) and fails if `six.h` gains an opcode the map does not know or an expected mnemonic disappears from the table. The current result is 48 of 50 opcodes covered, 2 exempt (`ALABEL`, a position-marker pseudo-operation that emits no bytes, and `ASUBI`, an alias whose encoding is that of an existing `sub reg64,imm32` record), 0 missing. A comparison by mnemonic *name* alone both undercounts and overcounts (`ACALLR` and `ASUBI` share encodings with records under other names, while `AMOVSXD` and `AXORPD` were real gaps), which is why the map is by opcode.
