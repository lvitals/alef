/*
 * Zilog Z80 (isa/tables/z80.tab): the 8080's backend (i8080_cpu) with the
 * Z80's own sequences - IX as the frame pointer and (ix+d) operands, LDIR,
 * DJNZ, SBC HL,DE, BIT, SET/RES and the CB shifts. Jumps are written long
 * (JP); the assembler shortens the ones in reach to JR (.RELAX in z80.tab).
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

/* HL = IX + off; clobbers BC */
static void
z80addr(long off)
{
	emit("\tpush ix\n\tpop hl\n");
	if(off != 0)
		emit("\tld bc,%ld\n\tadd hl,bc\n", off);
}

/* (ix+off) .. (ix+off+n-1) reachable with an 8-bit displacement */
static int
z80near(long off, int n)
{
	return off >= -128 && off + n - 1 <= 127;
}

static void
z80enter(void)
{
	emit("\tpush ix\n\tld ix,0\n\tadd ix,sp\n");
}

static void
z80leave(const char *tail)
{
	emit("\tld sp,ix\n\tpop ix\n");
	if(tail != nil)
		emit("\tjp %s\n", tail);
	else
		emit("\tret\n");
}

static void
z80copy(void)
{
	emit("\tldir\n");
}

static void
z80loop(long l)
{
	emit("\tdjnz __z80_L%ld\n", l);
}

static void
z80sub(void)
{
	emit("\tand a\n\tsbc hl,de\n");
}

static void
z80cmp(int eq)
{
	USED(eq);
	emit("\tand a\n\tsbc hl,de\n");
}

static void
z80eq(void)
{
	emit("\tand a\n\tsbc hl,de\n\tadd hl,de\n");
}

static void
z80shr(IrSign sign)
{
	emit(sign == IR_SIGNED ? "\tsra h\n\trr l\n" : "\tsrl h\n\trr l\n");
}

/* BIT b,H/L: Z when the bit is clear */
static void
z80bit(int k)
{
	emit("\tbit %d,%s\n", k & 7, k < 8 ? "l" : "h");
}

void
z80_cpu(ZCpu *c)
{
	i8080_cpu(c);
	c->spframe = 0;		/* IX is the frame pointer */
	c->indexregs = 1;
	c->cbbits = 1;
	c->addr = z80addr;
	c->near = z80near;
	c->enter = z80enter;
	c->leave = z80leave;
	c->copy = z80copy;
	c->loop = z80loop;
	c->sub = z80sub;
	c->cmp = z80cmp;
	c->eq = z80eq;
	c->shr = z80shr;
	c->bit = z80bit;
}

ZBACKEND(z80, TARGET_ARCH_Z80);
