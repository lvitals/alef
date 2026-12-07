/*
 * ASCII R800 (isa/tables/r800.tab): the Z80's backend (z80_cpu) with its
 * multiplies - MULUB for the 8-bit product, MULUW for the 16-bit one -
 * in the operand forms kept as guaranteed (MULUB A,B/C/D/E, MULUW
 * HL,BC/SP).
 */
#include <u.h>
#include <libc.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "../backend.h"
#include "../../middle/ir.h"
#include "../8080/zsel.h"

#define emit zsel_emit
#define newlabel zsel_newlabel

/* DE:HL = HL * BC; the low word is the product */
static void
r800mul(void)
{
	emit("\tld b,d\n\tld c,e\n\tmuluw hl,bc\n");
}

/* HL = A * B; L is the low byte */
static void
r800mul8(void)
{
	emit("\tld a,l\n\tld b,e\n\tmulub a,b\n");
}

void
r800_cpu(ZCpu *c)
{
	z80_cpu(c);
	c->mul = r800mul;
	c->mul8 = r800mul8;
}

ZBACKEND(r800, TARGET_ARCH_R800);
