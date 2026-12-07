/*
 * alef-as's assembly-text parser: turns a .s file into a flat list of
 * Stmt (label definitions, instructions, and now data/linkage
 * directives - see the table-format contract's own note on why ARGS operand
 * ROLES, not real surface syntax, are this table format's concern:
 * THIS file is where real surface syntax ("mov rax, rbx", "[rbp-8]",
 * "loop:") gets turned into the logical operand shapes encode.c
 * matches against a TabInstr's own ARGS).
 *
 * v1 syntax (see the corresponding component alongside this file for the exact grammar
 * and its current limitations):
 *   label:
 *   label: mnemonic op[, op...]
 *   mnemonic op[, op...]
 *   .data / .text            - switch which section subsequent
 *                               labels/instructions/bytes land in
 *                               (default: .text, matching every
 *                               .s file written before this existed)
 *   .globl name               - export a symbol (defined here or not)
 *                               by name; a label NOT .globl'd is
 *                               file-local (real assembler convention
 *                               - v1 used to make every label global,
 *                               see the corresponding component's own History)
 *   .byte N[,N...]             - raw literal bytes, in the current section
 *   .ascii "text"               - raw literal bytes from a string, no
 *                               trailing NUL added (same convention
 *                               as GNU as's own .ascii, not .asciz)
 *   .word name[+N]              - a 2-byte symbol ADDRESS slot (RelAbs16)
 *   .quad name[+N]              - an 8-byte symbol ADDRESS slot (not a
 *                               literal - always a RelAbs64, even for
 *                               a same-file symbol, same reasoning as
 *                               `mov reg64,imm64`'s own label case)
 * Operand forms: a register name (looked up in the target arch's own
 * TabReg[]), a decimal or 0x-hex integer literal (optionally signed),
 * [reg], [reg+N], [reg-N] (memory - base register + optional
 * displacement, SIB emitted automatically when the base is rsp/r12 -
 * same scope asm6.c's own encmem() covers; still no index register),
 * [symbol] (RIP-relative dereference of a GLOBAL - `OP_RIPMEM`, ARGS
 * role `ripmem` - distinct from a bare symbol; see the next form), or
 * a bare identifier (`OP_LABEL` - a jump/call target, OR a symbol's
 * own ADDRESS as a value in an `imm64`/`lea reg64,rel32` slot - never
 * a memory read, that's what the `[symbol]` form just above is for).
 */
#ifndef ALEF_AS_PARSE_H
#define ALEF_AS_PARSE_H

#include <stddef.h>
#include "tab_runtime.h"
#include "../objfmt/obj6.h"	/* Obj6Code/Obj6Data/Obj6Bss - Stmt.section values */

/* the longest identifier: a symbol or a label (generated players name
 * theirs at length) */
enum { MaxIdent = 128 };

enum {
	OP_REG,		/* u.reg: index into the arch's TabReg[] */
	OP_IMM,		/* u.imm: the integer value */
	OP_MEM,		/* u.mem: {basereg, disp} - [basereg+disp] */
	OP_LABEL,	/* u.label: symbol name text (jump/call target, or an imm64 address-of) */
	OP_RIPMEM,	/* u.label: `[symbol]` - a GLOBAL dereferenced RIP-relative,
			 * distinct from OP_LABEL (a bare symbol - no brackets -
			 * always means "this symbol's own ADDRESS as a value",
			 * the imm64/movabs or lea/ALEAPC role, never a memory
			 * read) - real assembly syntax already disambiguates by
			 * the brackets, same as OP_MEM's `[reg+disp]` does for a
			 * register base */
	OP_REGOFF,	/* u.mem: {basereg, disp} - `ix+d` without parentheses:
			 * an address computed from a register, not a memory
			 * reference (the eZ80's LEA/PEA) */
};

typedef struct {
	int kind;	/* OP_REG/OP_IMM/OP_MEM/OP_LABEL */
	int gotpcrel;	/* OP_RIPMEM written `sym@GOTPCREL(%rip)` / `[sym@GOTPCREL]`:
			 * the address is loaded from sym's GOT entry (RelGotPCRel32) */
	int plt;	/* OP_LABEL written `sym@PLT`: a call through the PLT
			 * (RelPlt32), even to a function this file defines */
	long addend;	/* OP_LABEL/OP_RIPMEM: `sym+N` - added to the symbol's address;
			 * an OP_RIPMEM with no symbol (u.label "") is the absolute
			 * address `(N)` itself */
	int part;	/* OP_LABEL `sym & 0xFF` (1) or `sym >> 8` (2): that byte of the
			 * symbol's 16-bit address (RelAbsLo8, RelAbsHi8) */
	char sublabel[MaxIdent];	/* OP_LABEL `sym-sub+N`: the distance of two labels of this
				 * file, in one section - a constant once laid out */
	char displabel[MaxIdent];	/* OP_MEM/OP_REGOFF `(ix+sym-sub+N)`: the displacement is that
				 * distance (sym here, sub in sublabel, N in u.mem.disp) */
	union {
		int reg;
		long imm;
		struct {
			int basereg;
			long disp;
			int hasindex;	/* SIB index: indexreg/scale (x86-64 only) */
			int indexreg;
			int scale;	/* 1, 2, 4, 8 (0 = 1) */
			int seg;	/* 0 none, 1 %fs, 2 %gs */
			int nobase;	/* absolute [disp32]: no base register (basereg unused) */
			int msize;	/* 0 unspecified; 1/2/4/8 bytes, from an AT&T b/w/l/q mnemonic suffix */
		} mem;
		char label[MaxIdent];
	} u;
} Operand;

enum { MaxOperands = 6 };

/*
 * Expressions that wait for the layout.  One the parser cannot reduce to
 * a constant plus a symbol - the size of a table (`. - table`), that size
 * divided, a sum of two distances - is kept as text under a name (the one
 * `NAME = expr` gives it, or one made up) and worked out by encode.c once
 * every label has its offset.  An operand that uses it reads
 * `name - AS_ABSZERO + N`: the distance of two labels, which every
 * statement already carries; AS_ABSZERO stands for the number 0.
 */
#define AS_ABSZERO	"..abs0"
/* the text of the expression waiting under `name` and the line it came
 * from; NULL when name is not one */
const char *as_deferred(const char *name, int *lineno);
/* the value of the constant `name` (NAME = number), 0 when there is none */
int as_constant(const char *name, long *v);
/* the value of the number written in tok (decimal, 0x, 0b, NNh), 0 when
 * tok is not one */
int as_number(const char *tok, long *v);

enum {
	STMT_LABEL,
	STMT_INSN,
	STMT_BYTES,	/* .byte / .ascii - raw data in the current section */
	STMT_GLOBL,	/* .globl name */
	STMT_WEAK,	/* .weak name: global, yielding to a strong definition */
	STMT_WORD,	/* .word name[+N] - a 2-byte symbol address (RelAbs16) */
	STMT_QUAD,	/* .quad name[+N] - an 8-byte symbol ADDRESS slot in the
			 * current section (always a RelAbs64, never a literal -
			 * unlike .byte, the value here is never known until
			 * alef-ld places sections, same reasoning as `mov
			 * reg64,imm64`'s own label case in encode.c) */
	STMT_LOC,	/* .loc N - the ORIGINAL .l source line the following
			 * instruction(s) came from (alef-cc's own Node.srcline,
			 * forwarded through the assembly text - amd64's direct
			 * six_object() path has no equivalent need for this,
			 * since it builds Obj6Line straight from Node.srcline
			 * itself, never through a text/alef-as round-trip).
			 * `Stmt.srcline` carries the value; encode.c's own pass 1
			 * already turns each one into an Obj6Line at the CURRENT
			 * code offset - final there, not just by pass 2: unlike a
			 * real relaxing assembler, every matched instruction here
			 * has one fixed length (encode.h's own header note), so
			 * pass 1's running code offset never moves once past a
			 * given point. Distinct from `Stmt.lineno`, which is
			 * always this .s FILE's own line,
			 * used only for alef-as's own diagnostics. `.file`
			 * (the compile unit's own source path) is NOT a Stmt
			 * kind - see as_parse_file()'s own `fileout` parameter,
			 * below: unlike `.loc`, a file has no code-offset
			 * position of its own to preserve, so there's nothing
			 * gained by carrying it through the statement stream. */
	STMT_SPACE,	/* .zero/.space/.skip N - reserve N zero bytes */
	STMT_ALIGN,	/* .align/.p2align/.balign N[, fill]: pad to a multiple of N
			 * (bytes[0] = fill, 0 if omitted) */
	STMT_DIFF,	/* .db/.dw `a-b+N`: the distance of two labels of this file
			 * (quadtarget - quadsub + quadaddend), amount = 1 or 2 bytes;
			 * written once the section is laid out */
	STMT_ORG,	/* .org N[, fill]: the section's offset moves on to N (never
			 * back), the gap filled with the byte (amount = N,
			 * bytes[0] = fill) */
	STMT_SET,	/* .set name, target (.equ): name is another name for
			 * target, a symbol this file defines (label = name,
			 * quadtarget = target) */
	STMT_SIZE,	/* .size name, .-name: name's size, from it to here
			 * (quadtarget = name); any other .size is skipped */
};

enum { MaxDirectiveBytes = 256 };

typedef struct {
	int kind;
	int lineno;
	int section;			/* Obj6Code, Obj6Data, or Obj6Bss - which section this stmt's own
					 * label/bytes/instruction bytes land in (STMT_GLOBL:
					 * unused, a .globl has no section of its own) */
	long labeladd;			/* STMT_LABEL: the label is this far from the location
					 * (`name = .+N`) */
	char label[MaxIdent];			/* STMT_LABEL's own label; STMT_INSN's OPTIONAL leading
					 * label; STMT_GLOBL's target name */
	char mnemonic[32];		/* STMT_INSN only */
	Operand operands[MaxOperands];	/* STMT_INSN only */
	int noperands;
	int norelax;			/* STMT_INSN under `.relax off`: a jump kept as written */
	unsigned char bytes[MaxDirectiveBytes];	/* STMT_BYTES only */
	int nbytes;
	char quadtarget[MaxIdent];		/* STMT_WORD/STMT_QUAD - symbol whose ADDRESS this slot holds
					 * (`label` above, if set, is this statement's OWN leading
					 * label - e.g. "ptr: .quad target" - a different name) */
	long quadaddend;		/* STMT_WORD/STMT_QUAD */
	char quadsub[MaxIdent];		/* STMT_DIFF: the label subtracted */
	long diffoff;			/* STMT_DIFF: its offset in the section */
	int att;			/* STMT_INSN written in AT&T syntax (source,dest; %reg; $imm; suffix) */
	long srcline;			/* STMT_LOC only: the original .l source line (see STMT_LOC's own note) */
	long amount;			/* STMT_SPACE byte count; STMT_ALIGN byte alignment; STMT_ORG offset */
} Stmt;

/*
 * A real, confirmed limit found running the implementation's external_parity
 * measurement against real vix (main.c's own suckless-style
 * amalgamation build - one translation unit #including ~15 real .c
 * files, the corresponding component's own note): that single file alone compiles to
 * ~197500 real statement lines, well over the old 65536. Sized to
 * that real number plus headroom (not 1<<20 - each Stmt carries a
 * fixed 256-byte .byte/.ascii buffer plus 6 fixed-size Operands, so
 * this is a real, non-trivial static array - no reason to size it
 * for a program that hasn't shown up yet), raised again only if a
 * real program needs more.
 */
enum { MaxStmts = 1 << 18 };

/*
 * Parses `path` against register names known to `archregs`/`nregs`
 * (so `mov rax, rbx` can already be told apart from `mov rax,
 * somelabel` at parse time - a bare identifier that IS a register
 * name becomes OP_REG, anything else becomes OP_LABEL). Fills `out`
 * (caller-supplied, `MaxStmts` capacity) and returns the count, or
 * exits the process via a diagnostic to stderr on any syntax error
 * (file:line, same convention as tab2c) - a parse error is never
 * partial/silent.
 *
 * `fileout`/`fileoutcap`: if non-NULL, a real `.file "path"` directive
 * (STMT_LOC's own note in parse.h has the full DWARF story) copies its
 * string here - `fileout[0]` stays 0 when no `.file` was seen (a
 * riscv64 `.s` compiled with alef-cc's own `-g0`, same "withhold the
 * data, don't emit it and discard it later" protocol `debuginfo`
 * already established at the alef-cc/obj6write() boundary - see
 * globl.h's own note). Pass NULL/0 to skip capturing it entirely (the
 * GNU inline-asm caller below has no use for a compile-unit filename).
 */
/* Adds a directory where `.include` looks for its files, after the current
 * directory and the one of the source */
void as_include_dir(const char *dir);

int as_parse_file(const char *path, const TabReg *regs, int nregs,
	Stmt *out, int maxstmts, char *fileout, size_t fileoutcap);

/*
 * Same parser over an in-memory buffer (`name` is only for diagnostics)
 * - what alef-cc uses to assemble a GNU inline-asm template.
 */
int as_parse_text(const char *name, const char *text, const TabReg *regs, int nregs,
	Stmt *out, int maxstmts, char *fileout, size_t fileoutcap);

/* The architecture the registers belong to, for diagnostics ("'ix' is
 * not a register of 8080"); none named: just "not a register". */
void as_setparsearch(const char *name);

#endif
