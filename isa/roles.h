/*
 * What an operand role of a .tab record (its ARGS: "r8", "rr", "ixmem",
 * "imm16", "rel8", "reg64"...) means: which operands it takes. One table
 * for the assembler, which matches the operands written against it
 * (alef-as/encode.c). A name that is no role is a fixed
 * operand: the record spells it (a register, a condition, `(hl)`, a
 * number).
 */
#ifndef ALEF_ISA_ROLES_H
#define ALEF_ISA_ROLES_H

#include "tab_runtime.h"

enum {
	ROLE_FIXED,	/* no role: the operand as the record spells it */
	ROLE_REG,	/* a register of the classes cls (encodings in mask) */
	ROLE_MEM,	/* (base[+index][+disp]) */
	ROLE_REGOFF,	/* base+disp, the address itself, no parentheses */
	ROLE_ABS,	/* (nn): the memory at an address */
	ROLE_PORT,	/* (n): an I/O port, 0-255 */
	ROLE_IMM,	/* a number */
	ROLE_REL,	/* a target relative to the instruction */
	ROLE_SIZED,	/* any memory form of a given size */
};

typedef struct {
	int		kind;
	/* ROLE_REG: a register of class cls[i] whose encoding has its bit
	 * in mask[i]; cls[0] NULL: any register */
	const char	*cls[2];
	unsigned	mask[2];
	/* ROLE_REG: the register's width (0: any); ROLE_IMM: the value's;
	 * ROLE_MEM: the signed displacement's (0: any); ROLE_SIZED: the
	 * memory's (0: any) */
	int		bits;
	/* ROLE_IMM: a symbol's address too (the width not checked: it is the
	 * address's) */
	int		label;
	/* ROLE_MEM, ROLE_REGOFF: the register names */
	const char	*base, *index;
} IsaRole;

/* the role called name in *r, and its kind; ROLE_FIXED when it is none */
int isa_role(const char *name, IsaRole *r);

/* whether register reg of regs[] is one the role takes */
int isa_role_reg(const IsaRole *r, const TabReg *regs, int reg);

/* the register of a ROLE_REG role whose encoding is enc, -1: none */
int isa_role_enc(const IsaRole *r, const TabReg *regs, int nregs, long enc);

#endif /* ALEF_ISA_ROLES_H */
