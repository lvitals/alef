# Part IV — Assembling, objects and linking

# Chapter 8. Architecture description tables (`.tab`)

The table compiler is `tools/tab2c/`; the tables are consumed by `alef-as`, `alef-ld` and the compiler's target layer (`isa/isa_target.[ch]`).

## 8.1 Why a table file

The assembler's job is mechanical: given a mnemonic and a set of operands, find the one matching encoding rule and emit bytes (plus possibly a relocation). Nothing in that logic is architecture-specific — the lookup, the ModRM/REX bit-packing, the scattering of a number over the fields of a word and the relocation bookkeeping are one small piece of hand-written C (`alef-as`'s `encode.c`, not generated). What is architecture-specific is *data*: which mnemonics exist, what bytes/fields they encode to, which registers exist and what role they play in the ABI. `.tab` describes that data and `tab2c` compiles it to a `static const` C table. This is the same split TASM uses (`tasm/rules.c` is the hand-written interpreter, `tasm/tables/*.tab` is data), but compiled ahead of time rather than parsed at assembler run time, and typed instead of positional-column so it scales to instruction sets TASM was never designed for: variable-length x86-64 (REX/ModRM/SIB) and fixed-width RISC-V field encoding — genuinely two different *shapes* of encoding, both covered below (and Z80, whose opcodes carry register numbers in their own bits).

## 8.2 File structure

- Comments: a line whose first non-blank character is `;` or `#`. Blank lines are ignored.
- Every other line is a **directive** (`.NAME ...`) or an **instruction record** (`.INSTR ...`, technically also a directive, treated separately because it is the bulk of the file and has its own sub-grammar).
- Directives are processed strictly in file order. A `.REG`/`.ABI`/`.RELOC`/`.FORMAT`/`.CLASS`/`.ROLE` referenced by name in a later `.INSTR` must appear *before* it: `tab2c` is a deliberate single forward pass (no backpatching, no second pass).
- Fields are whitespace-separated tokens; no token may contain whitespace. The one exception is the operand list of `.INSTR`, whose commas may be followed by blanks.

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
- `class` — free-form register-file tag (`GPR`, `XMM`, `RVGPR`). Two operands must share a `class` to be interchangeable in an operand; `tab2c` does not interpret it beyond grouping/validation.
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

`next=<from>:<to>`, optional, is for an address built by two instructions: the one right after an instruction with this relocation, on the same symbol, has the relocation `<to>` where its record says `<from>`. That is how RISC-V's `addi` knows it completes an `auipc` and not a `lui`:

```
.RELOC R_RISCV_PCREL_HI20 size=4 pcrel=1 next=R_RISCV_LO12_I:R_RISCV_PCREL_LO12_I
```

## 8.7 Instruction classes — `.CLASS` (optional)

Kept from TASM's `CLASS` field / `-x` option: a table can describe more than the assembler enables by default (for example SSE4 versus baseline SSE2), and `alef-as -x<mask>` can pick.

```
.CLASS base=0x01
.CLASS sse2=0x02
```

`.CLASS name=bit` declares a class. `.CLASS name`, with no value, opens a block: every instruction below it is of that class, until the next one or the end of the file, so the class is written once for a whole group:

```
.CLASS z80u
.INSTR sll  r:r8 = CB 00110rrr
.INSTR in0       = ED 70
```

A `CLASS=` field on one `.INSTR` overrides the block for that record alone. Outside any block an instruction is of class `base`. A block ends with its file: an `.INCLUDE` neither inherits nor changes the block of the file that includes it. A class must be declared before it is used.

### Literal operands — `.KEYWORD` (optional)

An operand that is neither a role (Section 8.9), a register, a `(register)` nor a number is a word of the assembly syntax: the condition of `jp nz,nn`, the `i` of `ld a,i`. The table declares those words, so a mistyped role (`reg46`) is an error and not one more word:

```
.KEYWORD nz z nc po pe p m
```

### Families of instructions — `.EACH` / `.END` (optional)

Many instructions differ only by a name and a few bits. `.EACH` writes them once:

```
.EACH op,n  add,000  adc,001  sub,010  sbc,011  and,100  xor,101  or,110  cp,111
.INSTR {op} a, r:r8   = 10{n}rrr
.INSTR {op} a, n:imm8 = 11{n}110 n
.END
```

The first field names one to four variables; each following field gives one value to each of them. Every line down to `.END` is read once per group of values, in order, with `{name}` replaced by its value — anywhere in the line: a mnemonic, an operand, the bits of a byte. The table is the same as with the lines written out. A block holds no other `.EACH` and no `.INCLUDE`.

### Shorter jumps — `.RELAX` (optional)

`.RELAX <long> <short>` names two mnemonics for the same jump. The assembler lays the code out with the long form, then rewrites as the short one every jump whose target the short form reaches (`.relax off` in the source keeps them as written). The pair is ignored by a processor that lacks either form (the 8080 has no `jr`).

```
.RELAX jp   jr
.RELAX jpnz jrnz
```

### Far branches — `.FAR` (optional)

`.FAR <branch> <opposite> <jump> [<register>]` says what to do with a branch to a label of the same file out of its reach: the opposite branch, over a jump to the label. The register is the jump's operand before the target.

```
.FAR beq bne jal zero
```

`beq a0,a1,x`, with `x` more than 4 KiB away, becomes `bne a0,a1` over a `jal zero,x`.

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
.CLASS z80
.INSTR djnz e:rel8 = 10 e
```

The Z80 family: `8080.tab` is the root (header, base registers, relocations); `z80.tab` includes it; `z180.tab`, `r800.tab` and `z280.tab` include `z80.tab`; `ez80.tab` includes `z180.tab`. The path is relative to the including file. An ancestor's own `.ARCH` is ignored; its other header directives are the family's. A file is read once however often it is reached, and its records keep their place, so a parent's records come first in the "first match wins" order. Registers a processor declares are names for it and its descendants only; one that would take a common name away from user symbols (the eZ80's `I`, `MB`) gets its own mnemonic instead.

## 8.8 The two encoding styles

x86-64 is a variable-length byte-stream ISA (prefixes, opcode bytes, optional ModRM/SIB, optional immediate) — instructions naturally describe as "emit these bytes in this order, some computed from operands." RISC-V is a fixed-width bit-field ISA (every instruction is exactly 32 bits, split into named fields whose meaning is fixed by one of six base formats) — instructions naturally describe as "these fields get these values." Forcing one shape onto the other yields either an unreadable x86 table (REX/ModRM pretended to be "just fields") or an unreadable RISC-V table (an I-type instruction pretended to be "a sequence of bytes", losing the fact that `imm[11:0]` does not start on a byte boundary). One directive therefore picks the shape per file, set once near the top (`.ENCSTYLE bytes|fields`), applying to every `.INSTR` in the file.

### 8.8.1 `bytes` style (x86-64, Z80 and friends)

A record reads as the manual does: the instruction, `=`, and its bytes from left to right. An operand is written `name:role`; the name, chosen by the author, says where the operand goes.

```
.INSTR ld   d:r8, s:r8        = 01dddsss
.INSTR ld   r:r8, n:imm8      = 00rrr110 n
.INSTR bit  b:imm3, m:ixmem   = DD CB m 01bbb110
.INSTR mov  d:reg64, s:reg64  = REX.W 89 modrm(s,d)
.INSTR mov  r:reg64, n:imm32  = REX.W C7 modrm(0,r) n
.INSTR push r:reg64           = REX? 50+r
.INSTR call e:rel32           = E8 e@R_X86_64_PC32
.INSTR syscall                = 0F 05
```

| After the `=` | Meaning |
|---|---|
| `C9` | A byte: two hexadecimal digits, in upper case |
| `01dddsss` | A byte bit by bit: `0` and `1` are themselves, a run of one letter holds the low bits of the operand of that name — a register's encoding number or a number (`BIT 5,a`) |
| `n` | The bytes of operand `n`, lowest first, as many as its role says: `imm8` and an `(ix+d)` displacement one, `imm16` two, `imm32` four, an address (`addr16`, `ripmem`) a word of the machine. A `rel8` or `rel32` operand is the distance from the end of the instruction |
| `n.b` `n.w` `n.d` `n.q` | The same in 1, 2, 4 or 8 bytes. `alef-as` refuses a number that does not fit (`mov al,256`) |
| `n@R_X86_64_PC32` | The same, and the relocation (`.RELOC`) `alef-as` writes when the target is a symbol of another file. Also after a `modrm()` with a RIP-relative operand |
| `50+r` | The byte plus the low 3 bits of register `r`; its fourth bit goes to REX.B |
| `modrm(r,m)` | The ModRM byte, with the SIB byte and displacement it needs: `r` in the `reg` field, `m` — a register or memory — in `rm`. When `m` is a `ripmem` or `rel32` operand the form is RIP-relative and the 4-byte displacement is included |
| `modrm(4,m)` | The same with a constant in `reg` (Intel's `/4`) |
| `REX.W` | A REX prefix with `W=1` (64-bit operand) |
| `REX?`, `REX8` | A REX prefix with `W=0` when the operands need one: a register of number 8–15, or `spl`/`bpl`/`sil`/`dil`, which without it would be `ah`/`ch`/`dh`/`bh`. `REX8` marks the records of byte operands |

An operand the record spells out (`a`, `hl`, `nz`, `0x38`) needs no name: it is already in the bytes. `modrm()` may cite it by itself, as in `mov ah, m:mem = 8A modrm(ah,m)`. By convention `d` and `s` are destination and source, `r` a lone register, `n` a number or address, `m` memory, `e` a jump target and `b` a bit number.

A record with no `REX` token, given a register that needs one, is an error of `alef-as` (`mov ah,[r9]` does not exist).

### 8.8.2 `fields` style (RISC-V and friends)

First declare each base format once:

```
.FORMAT R  bits=32 layout=funct7:7 rs2:5 rs1:5 funct3:3 rd:5 opcode:7
.FORMAT I  bits=32 layout=imm[11:0] rs1:5 funct3:3 rd:5 opcode:7
.FORMAT SH bits=32 layout=funct6:6 shamt:6 rs1:5 funct3:3 rd:5 opcode:7
.FORMAT S  bits=32 layout=imm[11:5] rs2:5 rs1:5 funct3:3 imm[4:0] opcode:7
.FORMAT B  bits=32 layout=imm[12|10:5] rs2:5 rs1:5 funct3:3 imm[4:1|11] opcode:7
.FORMAT U  bits=32 layout=imm[19:0] rd:5 opcode:7
.FORMAT J  bits=32 layout=imm[20|10:1|11|19:12] rd:5 opcode:7
```

`layout` lists the fields from the **top bit down**. `rd:5` is a field of 5 bits. `imm[12|10:5]` says which bits of the value `imm` the field holds, from its own top bit down, in the notation of the RISC-V manual: bit 12, then bits 10 to 5. A value may be spread over several fields of the same name. The widths must sum to `bits`, and no bit of a value may be in two places.

After the `=` come the format, the fields that are constant and, for an operand that may be a symbol of another file, its relocation:

```
.INSTR addi  rd, rs1, imm:imm12      = I opcode=0010011 funct3=000 imm@R_RISCV_LO12_I
.INSTR add   rd, rs1, rs2            = R opcode=0110011 funct3=000 funct7=0000000
.INSTR srai  rd, rs1, shamt:shamt6   = SH opcode=0010011 funct3=101 funct6=010000
.INSTR beq   rs1, rs2, imm:rel13     = B opcode=1100011 funct3=000 imm@R_RISCV_BRANCH
.INSTR ecall                         = I opcode=1110011 funct3=000 rs1=00000 rd=00000 imm=000000000000
```

Every operand fills the field of its own name; `rd` stands for `rd:rd`, a role that is its own name, and `imm:imm12` is a 12-bit number for the field `imm`, or for all the fields of that name. Together they must hold every bit of the role; only a distance (`rel13`) may leave out its low bits, always 0, which `alef-as` then checks. `imm@R_RISCV_LO12_I` is the relocation of the operand `imm`. A constant is a bit pattern of exactly the width of its field, a decimal number or a `0x` one. Every field of the format must get a value, once: a field left out, or given both ways, is an error.

## 8.9 Operand roles

The role says what the programmer may write there. Each table declares its own, with `.ROLE <name> <kind> [options]`, before the first record that uses it; a table that includes another has its roles too.

```
.ROLE r8     reg    class=R8
.ROLE r8n    reg    class=R8:0,1,2,3,4,5,7
.ROLE rr     reg    class=RR16 class=SP16
.ROLE reg64  reg    class=GPR bits=64
.ROLE ixmem  mem    base=ix bits=8
.ROLE imm3   count  bits=3
.ROLE imm16  imm    bits=16 label
.ROLE rel8   rel    bits=8
```

| Kind | The operand | Options |
|---|---|---|
| `reg` | A register | `class=` — one or two register classes (`.REG`), each with the encoding numbers it is limited to after a `:`; none: any register. `bits=` — its width |
| `imm` | A number | `bits=` — its width. `label` — a symbol's address too. `unsigned` — from 0 up (`fields` style). `signed` — the CPU extends its sign, so 2^(bits − 1) and up do not fit; without it both ranges do |
| `count` | A number from 0 to 2^bits − 1: a bit number, a shift | `bits=` |
| `rel` | A target, encoded as its distance | `bits=` — of the signed distance: its reach |
| `mem` | `(base)`, `(base+d)`, `(base+index)` | `base=`, `index=`; `bits=` — of the signed displacement, none: any |
| `regoff` | `base+d` without parentheses: the address itself | `base=`, `bits=` |
| `sized` | Any memory form, as in x86-64's ModRM | `bits=` — the size of the memory, none: any |
| `abs` | `(symbol)`, `[symbol]`: the memory at an address | |
| `port` | `(n)`: an I/O port, 0 to 255 | |

Anything else must be a register of the table, `(register)`, a number or a `.KEYWORD`, and matches only itself. Mapping the source syntax (`mov rax, [rbp-8]`, `movq -8(%rbp),%rax`) to this list is the work of `alef-as`'s parser. The order of the operands is the table's own (destination first), whatever the syntax of the source.

## 8.10 Complete `.INSTR` grammar

```
.INSTR <mnemonic> [<operand>, ...] = <encoding> [CLASS=<name>]

operand    : [name:]role | register | (register) | number | keyword
encoding   : { byte | pattern | byte+name | value | modrm | REX.W | REX? | REX8 }     (bytes)
           | format { field=constant | name@relocation }                              (fields)
byte       : two hexadecimal digits, upper case
pattern    : eight of 0, 1 and lower-case letters
value      : name[.b|.w|.d|.q][@relocation]
modrm      : modrm(name,name)[@relocation] | modrm(0-7,name)
```

- `mnemonic` — lowercase; matched case-insensitively by `alef-as` (source text is lowercased before lookup).
- Names are lower-case letters; one used in a `pattern` is a single letter. The `=` stands alone, between blanks; `modrm()` has none inside.
- Several `.INSTR` records may share a mnemonic (different operands). **Order matters**: as in TASM, the first matching record wins, so a more specific record must precede a more general one that would shadow it.

## 8.11 Worked examples

`isa/tables/x86_64.tab` (byte-stream style: the subset that `six.h`/`asm6.c` hand-encode, extended with `in`/`out`/`ins`/`outs`, x87 and SSE instructions, `lock` forms and every instruction used by the 30 x86-64 assembly files of the C library) and `isa/tables/riscv64.tab` (field style; the RV64I core plus the M extension operations the back-end uses). `isa/tables/8080.tab` is the shortest one to start from.

## 8.12 What `tab2c` checks

Beyond turning text into C literals, `tab2c` rejects at build time, with `file:line` diagnostics and a non-zero exit — and deliberately **never writes a partial/corrupt `.h`** on error:

- a directive referencing an undeclared `.REG`/`.ABI`/`.RELOC`/`.FORMAT`/`.CLASS` name;
- a name in the encoding that no operand has, or two operands of one name;
- (fields style) a field literal whose bit width exceeds the `.FORMAT`'s declared width for that field, and a `.FORMAT` field left unbound by an `.INSTR` record or bound twice;
- (fields style) a bit of a value in two places of a `.FORMAT`, fields that do not hold all the bits of the operand, a relocation on an operand that is never a symbol;
- a `.ROLE` of an unknown kind, without an option it needs or with one that means nothing to it, or naming a class or register the table does not have; a `.FAR` naming an instruction it does not have;
- any directive appearing before the required header block (`.ARCH`/`.ENDIAN`/`.WORDSIZE`/`.INSNALIGN`/`.STACKALIGN`/`.REDZONE`/`.ELFMACHINE`/`.ENCSTYLE`) is complete.
- a number that is not one (`.REG b R8 xyz 1`), a byte in lower case, a class or a keyword nobody declared;
- an operand that is no role, register, number or `.KEYWORD`, or a register role that no register of the table fits;
- an operand the programmer writes that the encoding does not use (`add n:imm8 = C6`, without its `n`);
- a register written as bytes, or a number that is not a whole number of bytes (`imm3`) outside a pattern;
- a letter of a pattern in two separate runs, a run too narrow for the encodings its registers have, or not as wide as its number; a `+r` over bits already set;
- an `.EACH` without its `.END`, a group with a value too many or too few, a `{name}` that is no variable of the block;
- a second record with the mnemonic and operands of an earlier one: the first always wins, so it would never be used.

These use the same code as the assembler (`isa/roles.c`), so both read a record alike. `make test-tab2c` runs `tab2c` over a table with each mistake (`tests/tab2c/bad/`).

The payoff of compiling tables ahead of time rather than parsing them at assembler run time (as TASM does): each of these mistakes is caught once, at `make` time, against every architecture's table at once — not the first time a `.s` file happens to exercise the broken record.

Related build check: `isa/check_six_coverage.sh` (`make check-six-coverage`, part of `make test`) keeps `isa/tables/x86_64.tab` from silently drifting out of sync with the real opcode set in `alef-cc/backend/amd64/six.h`.

**Coverage measurement.** The script extracts the opcode enumeration of `six.h`, keeps an explicit map from each opcode to its mnemonic (or an `EXEMPT` tag with the reason) and fails if `six.h` gains an opcode the map does not know or an expected mnemonic disappears from the table. The current result is 48 of 50 opcodes covered, 2 exempt (`ALABEL`, a position-marker pseudo-operation that emits no bytes, and `ASUBI`, an alias whose encoding is that of an existing `sub reg64,imm32` record), 0 missing. A comparison by mnemonic *name* alone both undercounts and overcounts (`ACALLR` and `ASUBI` share encodings with records under other names, while `AMOVSXD` and `AXORPD` were real gaps), which is why the map is by opcode.

**Two encoders, one set of bytes.** The compiler keeps its own encoder (`asm6.c`): it writes object code straight from `Inst` records, with no text in between. The table serves `alef-as` and is not generated from it. What holds the two together is `tests/unit/test_encoders.c`: it takes every form of every opcode, with every register and the immediates and displacements at the limits of each size, prints it as `-S` does, assembles it with the table, and requires the bytes `asm6.c` gave. An opcode added to `six.h` without its forms there fails the test.
