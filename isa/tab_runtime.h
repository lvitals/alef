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
} TabReloc;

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
	TOK_MODRM_REG,		/* /r=N,M                                u.modrm */
	TOK_MODRM_DIGIT,	/* /0../7[:M]                            u.modrmdigit */
	TOK_IMM,		/* ib/iw/id/iq[=N]                       u.imm */
	TOK_REL,		/* cb/cd[=N]                             u.rel */
	/*
	 * /rip=N - ModRM byte with reg field = operand N's encoding and a
	 * FIXED rm field (mod=00, rm=101: x86-64's own RIP-relative
	 * addressing form - real Intel encoding). Distinct from
	 * TOK_MODRM_REG because there is no second real operand to look
	 * up for the rm side; the displacement that follows is an
	 * ordinary TOK_REL (`cd`) token in the same record, mechanically
	 * identical to a jump/call's own rel32 - see the table-format contract's
	 * own note on this token, added to close the ALEAPC gap
	 * the table-driven toolchain's implementation found.
	 */
	TOK_MODRM_RIP,		/* /rip=N                                u.modrmrip */
	/* Byte-register form: emit REX if extension bits require it, or a
	 * byte register numbered 4..7 needs SPL/BPL/SIL/DIL rather than
	 * AH/CH/DH/BH. Unlike TOK_REXOPT, this can require a neutral 0x40. */
	TOK_REX8,		/* (no operand) */
	/*
	 * /f=N:W@S - fold operand N's low W bits into the PREVIOUS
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
	TOK_BITFIELD		/* /f=N:W@S                             u.bitfield */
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
		struct { int reg_operand; }			modrmrip;
		struct { int operand; int width; int shift; }	bitfield;
	} u;
} TabEncTok;

/* ---- "fields" encoding style (RISC-V and other fixed-width ISAs) ---- */

typedef struct {
	const char	*name;		/* field name, e.g. "opcode", "funct3", "rd" */
	int		width;		/* bits */
} TabFieldDef;

typedef struct {
	const char		*name;		/* format name: "R", "I", "S", "B", "U", "J", ... */
	const TabFieldDef	*fields;	/* MSB-first layout */
	int			nfields;
	int			bits;		/* total instruction width, e.g. 32 */
} TabFormat;

typedef struct {
	const char	*field;		/* which field of the record's FORMAT this sets */
	int		is_operand;	/* 1: value comes from ARGS[operand]. 0: literal */
	unsigned	literal;	/* value when is_operand==0 */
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
} TabArchitecture;

#endif /* ALEF_TAB_RUNTIME_H */
