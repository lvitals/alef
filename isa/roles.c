/*
 * The operand roles and instruction fields of the .tab files (roles.h).
 */
#include <string.h>
#include "roles.h"

int
isa_role(const TabRole *roles, int nroles, const char *name, IsaRole *r)
{
	static const IsaRole fixed = {ROLE_FIXED, {NULL, NULL}, {0, 0}, 0, 0, 0, 0, NULL, NULL};
	int i;

	*r = fixed;
	for(i = 0; i < nroles; i++)
		if(!strcmp(roles[i].name, name)) {
			*r = roles[i].role;
			break;
		}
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
		   regs[reg].enc < 32 && (r->mask[i] & 1u << regs[reg].enc))
			return 1;
	return 0;
}

unsigned
isa_field_bits(const TabFieldDef *f, long v)
{
	unsigned bits = 0;
	int i, n;

	for(i = 0; i < f->nparts; i++) {
		n = f->part[i].hi - f->part[i].lo + 1;
		bits = n >= 32 ? 0 : bits << n;
		bits |= (unsigned)((unsigned long)v >> f->part[i].lo) & (n >= 32 ? ~0u : (1u << n) - 1);
	}
	return bits;
}
