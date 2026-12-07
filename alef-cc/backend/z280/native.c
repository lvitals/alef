/*
 * Zilog Z280 (isa/tables/z280.tab): the Z80's backend (z80_cpu) with
 * MULTUW for the 16-bit product, DIVW/DIVUW for its quotient and
 * remainder, and LDA HL,(IX+dddd) for a frame address.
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

static void
z280mul(void)
{
	emit("\tmultuw hl,de\n");
}

/* DE:HL / BC: quotient in HL, remainder in DE */
static void
z280div(IrSign sign, int mod)
{
	emit("\tld b,d\n\tld c,e\n");
	if(sign == IR_SIGNED)
		emit("\tld a,h\n\tadd a\n\tsbc a\n\tld d,a\n\tld e,a\n\tdivw dehl,bc\n");
	else
		emit("\tld de,0\n\tdivuw dehl,bc\n");
	if(mod)
		emit("\tex de,hl\n");
}

/* HL = IX + off with the X addressing mode: LDA HL,(IX+dddd), any 16-bit
 * displacement, no BC */
static void
z280addr(long off)
{
	emit("\tlda hl,(ix%+ld)\n", off);
}

void
z280_cpu(ZCpu *c)
{
	z80_cpu(c);
	c->addr = z280addr;
	c->mul = z280mul;
	c->div = z280div;
}

ZBACKEND(z280, TARGET_ARCH_Z280);
