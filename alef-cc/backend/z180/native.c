/*
 * Zilog Z180 (isa/tables/z180.tab): the Z80's backend (z80_cpu) with MLT,
 * the Z180's 8x8 multiply, for the 8- and 16-bit products. The Z180's
 * other additions (TST, TSTIO, IN0/OUT0, the OTIM block outputs, SLP)
 * serve I/O and system code; the assembler has them all.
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

/*
 * HL * DE, low word = L*E + ((H*E + L*D) << 8): three MLTs, none of the
 * 16-iteration shift-and-add loop.
 */
static void
z180mul(void)
{
	emit("\tld b,l\n\tld c,e\n\tmlt bc\n\tpush bc\n"	/* L*E */
	     "\tld b,h\n\tld c,e\n\tmlt bc\n\tld a,c\n"		/* + H*E */
	     "\tld b,l\n\tld c,d\n\tmlt bc\n\tadd c\n"		/* + L*D */
	     "\tpop hl\n\tadd h\n\tld h,a\n");
}

/* L = L * E (low byte): one MLT */
static void
z180mul8(void)
{
	emit("\tld b,l\n\tld c,e\n\tmlt bc\n\tld l,c\n");
}

void
z180_cpu(ZCpu *c)
{
	z80_cpu(c);
	c->mul = z180mul;
	c->mul8 = z180mul8;
}

ZBACKEND(z180, TARGET_ARCH_Z180);
