/*
 * Shared type definitions for every table `tab2c` generates, and for
 * alef-as's own (future, hand-written) encoder that consumes them.
 * See the table-format contract for what each field means and where its
 * values come from. This header has no .c of its own — it is pure
 * type/enum definitions, included by every generated per-arch table
 * header under isa/build/ and by alef-as/src/encode.c.
 *
 * Deliberately dependency-free (stdint.h/stddef.h from the C99
 * standard library only, same as every other native.c/asm6.c/elf64.c
 * file in this project) - no external headers, no generated-vs-
 * runtime version skew possible since both sides always compile
 * against this exact file.
 */
#ifndef ALEF_TAB_RUNTIME_H
#define ALEF_TAB_RUNTIME_H

#include <stddef.h>
#include <stdint.h>

/* ---- architecture header info (.ARCH/.ENDIAN/.WORDSIZE/...) ---- */

typedef struct {
	const char	*arch;		/* e.g. "x86_64", "riscv64" */
	const char	*endian;	/* "little" or "big" */
	int		wordsize;	/* native GPR/pointer width, bytes */
	int		insnalign;	/* 1 for x86_64, 4 for RISC-V */
	int		stackalign;	/* required SP alignment at a call boundary, bytes */
	int		redzone;	/* bytes below SP a leaf may use unreserved, 0 if none */
	int		elfmachine;	/* ELF e_machine value; 0 for non-ELF targets */
} TabArchInfo;

/* ---- registers (.REG) ---- */

enum {
	TABREG_CALLER	= 1u << 0,	/* caller-saved */
	TABREG_CALLEE	= 1u << 1,	/* callee-saved */
	TABREG_SP	= 1u << 2,	/* this register IS the stack pointer */
	TABREG_FP	= 1u << 3,	/* this register IS the frame pointer */
	TABREG_EXT	= 1u << 4,	/* needs an encoding-extension bit (x86-64 REX.B/R/X; unused on RISC-V) */
};

typedef struct {
	const char	*name;		/* assembly-syntax name, lowercase */
	const char	*regclass;	/* free-form register-file tag: "GPR", "XMM", "RVGPR" */
	int		enc;		/* machine encoding number */
	int		size;		/* width, bytes */
	unsigned	flags;		/* TABREG_* bitmask */
} TabReg;

/* ---- named ABI register lists (.ABI) ---- */

typedef struct {
	const char	*name;		/* e.g. "CALL_INT", "SYSCALL", "RET_INT" */
	const int	*regs;		/* indices into the arch's TabReg[] array, in order */
	int		nregs;
} TabAbiList;

/* ---- relocation types (.RELOC) ---- */

typedef struct {
	const char	*name;		/* real ELF constant name, e.g. "R_X86_64_PC32" */
	int		size;		/* bytes patched at link time */
	int		pcrel;		/* 1: value relative to end of patched field. 0: absolute */
	/* next=<from>:<to>: the instruction right after the one with this
	 * relocation, on the same symbol, has <to> instead of <from>: the low
	 * half of a PC-relative address (RISC-V). NULL: none */
	const char	*nextfrom;
	const char	*nextto;
} TabReloc;

/* ---- operand roles (.ROLE): which operands a record takes ---- */

enum {
	ROLE_FIXED,	/* no role: the operand as the record spells it */
	ROLE_REG,	/* a register of the classes cls (encodings in mask) */
	ROLE_MEM,	/* (base[+index][+disp]) */
	ROLE_REGOFF,	/* base+disp, the address itself, no parentheses */
	ROLE_ABS,	/* (nn): the memory at an address */
	ROLE_PORT,	/* (n): an I/O port, 0-255 */
	ROLE_IMM,	/* a number */
	ROLE_COUNT,	/* a number from 0 to 2^bits - 1: a bit, a shift count */
	ROLE_REL,	/* a target relative to the instruction */
	ROLE_SIZED	/* any memory form of a given size */
};

typedef struct {
	int		kind;
	/* ROLE_REG: a register of class cls[i] whose encoding has its bit
	 * in mask[i]; cls[0] NULL: any register */
	const char	*cls[2];
	unsigned	mask[2];
	/* ROLE_REG: the register's width (0: any); ROLE_IMM, ROLE_COUNT: the value's;
	 * ROLE_REL: the signed distance's; ROLE_MEM: the signed displacement's
	 * (0: any); ROLE_SIZED: the memory's (0: any) */
	int		bits;
	/* ROLE_IMM: a symbol's address too (the width not checked: it is the
	 * address's) */
	int		label;
	/* ROLE_IMM of a fields-style table: from 0 up, never negative */
	int		nosign;
	/* ROLE_IMM: the CPU extends the sign, so 2^(bits-1) and up are out */
	int		sign;
	/* ROLE_MEM, ROLE_REGOFF: the register names */
	const char	*base, *index;
} IsaRole;

typedef struct {
	const char	*name;
	IsaRole		role;
} TabRole;

/* ---- instruction classes (.CLASS / CLASS=) ---- */

typedef struct {
	const char	*name;
	unsigned	bit;
} TabClass;

/* ---- processors (.CPU): which classes each member of the family executes ---- */

typedef struct {
	const char	*name;
	unsigned	classes;	/* TabClass bits it executes */
	int		isdefault;	/* the one -mcpu= selects when absent */
} TabCpu;

/*
 * ---- branch relaxation (.RELAX long short) ----
 * A jump written in its long form (`jp x`) is assembled in its short,
 * relative one (`jr x`) when the target lies within the short form's
 * reach; both forms take the one label operand.
 */
typedef struct {
	const char	*longform;
	const char	*shortform;
} TabRelax;

/*
 * ---- far branches (.FAR branch opposite jump [reg]) ----
 * A branch to a label out of its reach is assembled as the opposite one
 * over a jump: `beq a,b,x` as `bne a,b,.+8; jal zero,x`. reg is the jump's
 * operand before the target, NULL: none.
 */
typedef struct {
	const char	*branch;
	const char	*opposite;
	const char	*jump;
	const char	*reg;
} TabFar;

/* One architecture's processors alone: build/isa/cpus.h, for the driver */
typedef struct {
	const char	*arch;
	const TabCpu	*cpus;
	int		ncpus;
} TabCpuList;

/* ---- "bytes" encoding style (x86-64 and other variable-length/CISC ISAs) ---- */

typedef enum {
	TOK_BYTE,		/* literal prefix/opcode byte           u.literal */
	TOK_REXW,		/* force REX.W                          (no operand) */
	TOK_REXOPT,		/* REX only if required                 (no operand) */
	TOK_PLUSR,		/* fold operand's reg# into prior opcode u.plusr */
	TOK_MODRM_REG,		/* modrm(r,m)                            u.modrm */
	TOK_MODRM_DIGIT,	/* modrm(0-7,m)                          u.modrmdigit */
	TOK_IMM,		/* n, n.w: an operand's bytes             u.imm */
	TOK_REL,		/* e: a rel8/rel32 operand               u.rel */
	/*
	 * modrm(r,m), m a ripmem or rel32 - ModRM byte with reg field = operand N's encoding and a
	 * FIXED rm field (mod=00, rm=101: x86-64's own RIP-relative
	 * addressing form - real Intel encoding). Distinct from
	 * TOK_MODRM_REG because there is no second real operand to look
	 * up for the rm side; the displacement that follows is an
	 * ordinary TOK_REL token in the same record, mechanically
	 * identical to a jump/call's own rel32 - see the table-format contract's
	 * own note on this token, added to close the ALEAPC gap
	 * the table-driven toolchain's implementation found.
	 */
	TOK_MODRM_RIP,		/*                                       u.modrmrip */
	/* Byte-register form: emit REX if extension bits require it, or a
	 * byte register numbered 4..7 needs SPL/BPL/SIL/DIL rather than
	 * AH/CH/DH/BH. Unlike TOK_REXOPT, this can require a neutral 0x40. */
	TOK_REX8,		/* (no operand) */
	/*
	 * 01dddsss - fold operand N's low W bits into the PREVIOUS
	 * literal byte, at bit offset S from that byte's own LSB. Added
	 * for Z80 (a real, evidence-driven gap: Z80 has no ModRM
	 * equivalent at all - most opcodes instead embed one or two 3-bit
	 * register/bit-number fields directly into a literal opcode byte,
	 * e.g. `LD r,r'` = 01DDDSSS, dst in bits 5:3, src in bits 2:0 of
	 * the SAME byte - x86's own TOK_PLUSR only ever folds ONE
	 * register's bits into the FIXED low 3 bits, not an arbitrary
	 * bit-offset, and can't fold two different operands into two
	 * different ranges of one byte). Deliberately generic over WHAT
	 * fills the field: a register operand contributes its own `enc`
	 * (matching TOK_PLUSR's own convention), a plain immediate
	 * operand contributes its literal value (Z80's `BIT b,r`/`RES
	 * b,r`/`SET b,r` fold a bit-NUMBER 0-7 through this exact same
	 * mechanism, not a register at all) - one token kind covers both,
	 * since both are just "an N-bit value at a given shift," see
	 * the table-format contract's own note on why a second, register-only
	 * token kind would be pure duplication.
	 */
	TOK_BITFIELD		/*                                       u.bitfield */
} TabEncTokKind;

typedef struct {
	TabEncTokKind	kind;
	union {
		unsigned char	literal;
		struct { int operand; int size; }		plusr;      /* size: 1/2/4/8 */
		struct { int reg_operand; int rm_operand; }	modrm;
		struct { int digit; int rm_operand; }		modrmdigit;
		struct { int operand; int size; }		imm;        /* size: 1/2/4/8 */
		struct { int operand; int size; }		rel;        /* size: 1/4 */
		struct { int reg_operand, digit; }		modrmrip;	/* reg_operand 0: the digit */
		struct { int operand; int width; int shift; }	bitfield;
	} u;
} TabEncTok;

/* ---- "fields" encoding style (RISC-V and other fixed-width ISAs) ---- */

enum { TAB_MAXPARTS = 4 };

typedef struct {
	const char	*name;		/* field name, e.g. "opcode", "funct3", "rd" */
	int		width;		/* bits */
	/* the bits of the value it holds, from its top down: `imm[12|10:5]`
	 * is {12,12}, {10,5}; `rd:5` is {4,0} */
	int		nparts;
	struct { unsigned char hi, lo; } part[TAB_MAXPARTS];
} TabFieldDef;

typedef struct {
	const char		*name;		/* format name: "R", "I", "S", "B", "U", "J", ... */
	const TabFieldDef	*fields;	/* MSB-first layout */
	int			nfields;
	int			bits;		/* total instruction width, e.g. 32 */
} TabFormat;

typedef struct {
	int		field;		/* which field of the record's format this sets: its index */
	int		is_operand;	/* 1: value comes from ARGS[operand]. 0: literal */
	unsigned	literal;	/* the field's bits when is_operand==0 */
	int		operand;	/* 1-based ARGS index when is_operand==1 */
} TabFieldVal;

/* ---- instruction record (.INSTR) ---- */

typedef enum { TAB_ENC_BYTES, TAB_ENC_FIELDS } TabEncStyle;

typedef struct {
	const char		*mnemonic;
	const char		*args;		/* raw ARGS string, e.g. "reg64,reg64" or "" */
	const char *const	*argv;		/* ARGS comma-split into operand-role tokens */
	int			nargs;

	TabEncStyle		style;
	union {
		struct {
			const TabEncTok	*toks;
			int		ntoks;
		} bytes;
		struct {
			const char		*format;	/* TabFormat.name this record uses */
			const TabFieldVal	*vals;
			int			nvals;
		} fields;
	} enc;

	unsigned	class_bit;	/* TASM-style -x enable/disable mask (see TabClass) */
	const char	*reloc;		/* TabReloc.name this record may emit, or NULL */
	int		reloc_operand;	/* 1-based ARGS index that triggers it, 0 if reloc==NULL */
} TabInstr;

/*
 * One compiled-in target architecture, as isa/gen_architectures.sh
 * assembles them into isa/build/architectures.h - every .tab file
 * present under isa/ at build time gets one entry here, entirely
 * mechanically (the script just discovers <prefix>_archinfo/_regs/
 * _instrs/_instr_order by the naming convention tab2c's own -p
 * <prefix> flag establishes). alef-as's own `-march=<name>` flag
 * looks a name up in tab_architectures[] (isa/build/architectures.h)
 * to pick one of these at runtime - this is what makes "support a new
 * architecture" mean "add a .tab file", never "add a C case".
 */
typedef struct {
	const char		*name;
	const TabArchInfo	*info;
	const TabReg		*regs;
	int			nregs;
	const TabFormat		*formats;	/* fields-style only; 1 inert entry + nformats==0 for bytes-style tables (tab2c's own note on why) */
	int			nformats;
	const TabAbiList	*abilists;	/* .ABI CALL_INT/SYSCALL/RET_INT/... - every .tab declares at least one, unlike formats */
	int			nabilists;
	const TabInstr		*instrs;
	int			ninstr;
	const int		*instr_order;	/* see tab2c's own note on this array */
	const TabClass		*classes;
	int			nclasses;
	const TabCpu		*cpus;		/* 1 inert entry + ncpus==0 for a table without .CPU */
	int			ncpus;
	const TabRelax		*relax;		/* 1 inert entry + nrelax==0 for a table without .RELAX */
	int			nrelax;
	const TabReloc		*relocs;
	int			nrelocs;
	const TabRole		*roles;		/* .ROLE */
	int			nroles;
	const TabFar		*far;		/* 1 inert entry + nfar==0 for a table without .FAR */
	int			nfar;
} TabArchitecture;

#endif /* ALEF_TAB_RUNTIME_H */
