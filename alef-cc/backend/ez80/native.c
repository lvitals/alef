/*
 * Zilog eZ80 in Z80 mode (isa/tables/ez80.tab): the Z180's backend
 * (z180_cpu) with LEA (a frame address without BC), LD rr,(IX+d) /
 * LD (IX+d),HL (a 16-bit local in one instruction) and PEA (a local's
 * address pushed as an argument).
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
ez80addr(long off)
{
	if(off >= -128 && off <= 127)
		emit("\tlea hl,ix%+ld\n", off);
	else
		emit("\tpush ix\n\tpop hl\n\tld bc,%ld\n\tadd hl,bc\n", off);
}

/* LD rr,(IX+d) / LD (IX+d),HL: a 16-bit local in one instruction */
static int
ez80ldword(const char *rr, long off)
{
	emit("\tld %s,(ix%+ld)\n", rr, off);
	return 1;
}

static int
ez80stword(long off)
{
	emit("\tld (ix%+ld),hl\n", off);
	return 1;
}

/* PEA IX+d: the address of a local onto the stack */
static int
ez80pushaddr(long off)
{
	emit("\tpea ix%+ld\n", off);
	return 1;
}

void
ez80_cpu(ZCpu *c)
{
	z180_cpu(c);
	c->addr = ez80addr;
	c->ldword = ez80ldword;
	c->stword = ez80stword;
	c->pushaddr = ez80pushaddr;
}

ZBACKEND(ez80, TARGET_ARCH_EZ80);
