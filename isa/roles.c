/*
 * The operand roles of the .tab files (roles.h).
 */
#include <stdlib.h>
#include <string.h>
#include "roles.h"

#define ALL	(~0u)
#define B(n)	(1u << (n))

typedef struct {
	const char	*name;
	IsaRole		role;
} Named;

static const Named roles[] = {
	/* x86-64: the vector registers */
	{"xmm",		{ROLE_REG, {"XMM", NULL}, {ALL, 0}, 0, 0, NULL, NULL}},
	/* RISC-V: one flat register file, no classes or widths to tell apart */
	{"rd",		{ROLE_REG, {NULL, NULL}, {ALL, 0}, 0, 0, NULL, NULL}},
	{"rs1",		{ROLE_REG, {NULL, NULL}, {ALL, 0}, 0, 0, NULL, NULL}},
	{"rs2",		{ROLE_REG, {NULL, NULL}, {ALL, 0}, 0, 0, NULL, NULL}},
	/* Z80: r8 is B/C/D/E/H/L/A and `(hl)` (a register of the table, enc
	 * 6, in the same 3-bit field); rr and qq are BC/DE/HL and SP (LD
	 * rr,nn, INC rr, ADD HL,rr) or AF (PUSH, POP), the field's 11 */
	{"r8",		{ROLE_REG, {"R8", NULL}, {ALL, 0}, 0, 0, NULL, NULL}},
	{"rr",		{ROLE_REG, {"RR16", "SP16"}, {ALL, ALL}, 0, 0, NULL, NULL}},
	{"qq",		{ROLE_REG, {"RR16", "AF16"}, {ALL, ALL}, 0, 0, NULL, NULL}},
	/* r8 without `(hl)`: the other operand of LD r,(IX+d), where (IX+d)
	 * takes that slot */
	{"r8n",		{ROLE_REG, {"R8", NULL}, {ALL & ~B(6), 0}, 0, 0, NULL, NULL}},
	/* with a DD/FD prefix H and L are IXH/IXL (IYH/IYL): B/C/D/E/A or the
	 * index register's halves, never H, L or (HL) in the same instruction */
	{"r8ix",	{ROLE_REG, {"R8", "IXHL"}, {B(0) | B(1) | B(2) | B(3) | B(7), ALL}, 0, 0, NULL, NULL}},
	{"r8iy",	{ROLE_REG, {"R8", "IYHL"}, {B(0) | B(1) | B(2) | B(3) | B(7), ALL}, 0, 0, NULL, NULL}},
	/* (ix+d), (iy+d): a signed byte; the prefix tells them apart */
	{"ixmem",	{ROLE_MEM, {NULL, NULL}, {0, 0}, 8, 0, "ix", NULL}},
	{"iymem",	{ROLE_MEM, {NULL, NULL}, {0, 0}, 8, 0, "iy", NULL}},
	/* Z280: any displacement; the one-byte records come first in the
	 * table and take the displacements they can */
	{"hlmem16",	{ROLE_MEM, {NULL, NULL}, {0, 0}, 0, 0, "hl", NULL}},
	{"ixmem16",	{ROLE_MEM, {NULL, NULL}, {0, 0}, 0, 0, "ix", NULL}},
	{"iymem16",	{ROLE_MEM, {NULL, NULL}, {0, 0}, 0, 0, "iy", NULL}},
	{"pcmem",	{ROLE_MEM, {NULL, NULL}, {0, 0}, 0, 0, "pc", NULL}},
	{"spmem",	{ROLE_MEM, {NULL, NULL}, {0, 0}, 0, 0, "sp", NULL}},
	{"hlixmem",	{ROLE_MEM, {NULL, NULL}, {0, 0}, 0, 0, "hl", "ix"}},
	{"hliymem",	{ROLE_MEM, {NULL, NULL}, {0, 0}, 0, 0, "hl", "iy"}},
	{"ixiymem",	{ROLE_MEM, {NULL, NULL}, {0, 0}, 0, 0, "ix", "iy"}},
	/* eZ80: LEA rr,IX+d, PEA IX+d */
	{"ixoff",	{ROLE_REGOFF, {NULL, NULL}, {0, 0}, 8, 0, "ix", NULL}},
	{"iyoff",	{ROLE_REGOFF, {NULL, NULL}, {0, 0}, 8, 0, "iy", NULL}},
	/* x86-64's rip+symbol; the Z80's (nn), apart from LD rr,nn */
	{"ripmem",	{ROLE_ABS, {NULL, NULL}, {0, 0}, 0, 0, NULL, NULL}},
	/* IN A,(n), OUT (n),A */
	{"port",	{ROLE_PORT, {NULL, NULL}, {0, 0}, 8, 0, NULL, NULL}},
	/* a symbol's address as the value: movabs reg,sym (x86-64), lui and
	 * addi's hi20/lo12 (RISC-V), LD HL,table and JP/CALL nn (Z80) */
	{"imm64",	{ROLE_IMM, {NULL, NULL}, {0, 0}, 64, 1, NULL, NULL}},
	{"imm12",	{ROLE_IMM, {NULL, NULL}, {0, 0}, 12, 1, NULL, NULL}},
	{"imm20",	{ROLE_IMM, {NULL, NULL}, {0, 0}, 20, 1, NULL, NULL}},
	{"imm16",	{ROLE_IMM, {NULL, NULL}, {0, 0}, 16, 1, NULL, NULL}},
	{"addr16",	{ROLE_IMM, {NULL, NULL}, {0, 0}, 16, 1, NULL, NULL}},
	{"mem",		{ROLE_SIZED, {NULL, NULL}, {0, 0}, 0, 0, NULL, NULL}},
};

/* the roles made of a name and a width: regN, immN, memN, relN */
static const IsaRole regn = {ROLE_REG, {"GPR", NULL}, {ALL, 0}, 0, 0, NULL, NULL};
static const IsaRole immn = {ROLE_IMM, {NULL, NULL}, {0, 0}, 0, 0, NULL, NULL};
static const IsaRole memn = {ROLE_SIZED, {NULL, NULL}, {0, 0}, 0, 0, NULL, NULL};
static const IsaRole reln = {ROLE_REL, {NULL, NULL}, {0, 0}, 0, 0, NULL, NULL};
static const IsaRole fixed = {ROLE_FIXED, {NULL, NULL}, {0, 0}, 0, 0, NULL, NULL};

/* a role made of prefix and a width (digits only, or none when bare):
 * that width, -1: not one */
static int
width(const char *name, const char *prefix, int bare)
{
	size_t n = strlen(prefix);
	const char *p;

	if(strncmp(name, prefix, n) != 0)
		return -1;
	if(name[n] == '\0')
		return bare ? 0 : -1;
	for(p = name + n; *p; p++)
		if(*p < '0' || *p > '9')
			return -1;
	return atoi(name + n);
}

int
isa_role(const char *name, IsaRole *r)
{
	size_t i;
	int w;

	for(i = 0; i < sizeof roles / sizeof roles[0]; i++)
		if(!strcmp(roles[i].name, name)) {
			*r = roles[i].role;
			return r->kind;
		}
	/* the width: a register's .size, a number's range, a memory
	 * form's size (AT&T's b/w/l/q suffix: incl (%rdi)) */
	if((w = width(name, "reg", 1)) >= 0)
		*r = regn;
	else if((w = width(name, "imm", 1)) >= 0)
		*r = immn;
	else if((w = width(name, "mem", 0)) >= 0)
		*r = memn;
	else if((w = width(name, "rel", 1)) >= 0)
		*r = reln;
	else {
		*r = fixed;
		return r->kind;
	}
	r->bits = w;
	return r->kind;
}

int
isa_role_reg(const IsaRole *r, const TabReg *regs, int reg)
{
	int i;

	if(r->kind != ROLE_REG)
		return 0;
	if(r->cls[0] == NULL)
		return 1;
	if(r->bits != 0 && regs[reg].size * 8 != r->bits)
		return 0;
	for(i = 0; i < 2 && r->cls[i] != NULL; i++)
		if(!strcmp(regs[reg].regclass, r->cls[i]) && regs[reg].enc >= 0 &&
		   regs[reg].enc < 32 && (r->mask[i] & B(regs[reg].enc)))
			return 1;
	return 0;
}

int
isa_role_enc(const IsaRole *r, const TabReg *regs, int nregs, long enc)
{
	int i, reg;

	if(r->kind != ROLE_REG || enc < 0 || enc >= 32)
		return -1;
	/* no class: the first register with the encoding */
	if(r->cls[0] == NULL) {
		for(reg = 0; reg < nregs; reg++)
			if(regs[reg].enc == enc)
				return reg;
		return -1;
	}
	/* the first class that allows the encoding: r8ix's 4 is IXH */
	for(i = 0; i < 2 && r->cls[i] != NULL; i++) {
		if(!(r->mask[i] & B(enc)))
			continue;
		for(reg = 0; reg < nregs; reg++)
			if(regs[reg].enc == enc && !strcmp(regs[reg].regclass, r->cls[i]) &&
			   isa_role_reg(r, regs, reg))
				return reg;
	}
	return -1;
}
