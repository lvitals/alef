/*
 * What the operand roles and the instruction fields of a .tab mean, for
 * the two programs that read them: tab2c, which checks each record, and
 * alef-as, which matches the operands written against it and encodes them.
 * The roles themselves are the table's (.ROLE). A name that is no role is
 * a fixed operand: the record spells it (a register, a condition, `(hl)`,
 * a number).
 */
#ifndef ALEF_ISA_ROLES_H
#define ALEF_ISA_ROLES_H

#include "tab_runtime.h"

/* the role called name in *r, and its kind; ROLE_FIXED when it is none */
int isa_role(const TabRole *roles, int nroles, const char *name, IsaRole *r);

/* whether register reg of regs[] is one the role takes */
int isa_role_reg(const IsaRole *r, const TabReg *regs, int reg);

/* the bits of the value v that field f holds, lowest at bit 0 */
unsigned isa_field_bits(const TabFieldDef *f, long v);

#endif /* ALEF_ISA_ROLES_H */
