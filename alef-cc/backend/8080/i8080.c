/*
 * Intel 8080: the root of the Z80 family's backends (isa/tables/8080.tab).
 * The 8080 has no index register, no relative jumps, no CB/ED prefixes:
 * a function addresses its frame from SP (LD HL,k / ADD HL,SP, spframe),
 * with the same layout as the Z80's IX frame - the return address at
 * (frame+2), the first argument at (frame+4). Only a function whose SP
 * moves at run time (alloca) keeps a frame pointer: in memory
 * (__z80_fp, runtime/bare/z80), saved on the stack the way the Z80
 * pushes IX - the hooks below.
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

/* HL = frame + off; clobbers BC */
static void
i8080addr(long off)
{
	emit("\tld hl,(__z80_fp)\n");
	if(off != 0)
		emit("\tld bc,%ld\n\tadd hl,bc\n", off);
}

static void
i8080enter(void)
{
	emit("\tld hl,(__z80_fp)\n\tpush hl\n\tld hl,0\n\tadd hl,sp\n\tld __z80_fp,hl\n");
}

/* the result stays in HL (through DE) */
static void
i8080leave(const char *tail)
{
	emit("\tex de,hl\n\tld hl,(__z80_fp)\n\tld sp,hl\n\tpop hl\n\tld __z80_fp,hl\n"
	     "\tex de,hl\n");
	if(tail != nil)
		emit("\tjp %s\n", tail);
	else
		emit("\tret\n");
}

static void
i8080copy(void)
{
	long l = newlabel();

	emit("__z80_L%ld:\n\tld a,(hl)\n\tstade\n\tinc hl\n\tinc de\n\tdec bc\n"
	     "\tld a,b\n\tor c\n\tjpnz __z80_L%ld\n", l, l);
}

static void
i8080loop(long l)
{
	emit("\tdec b\n\tjpnz __z80_L%ld\n", l);
}

static void
i8080sub(void)
{
	emit("\tld a,l\n\tsub e\n\tld l,a\n\tld a,h\n\tsbc d\n\tld h,a\n");
}

static void
i8080cmp(int eq)
{
	if(eq)
		emit("\tld a,l\n\tsub e\n\tld c,a\n\tld a,h\n\tsbc d\n\tor c\n");
	else
		emit("\tld a,l\n\tsub e\n\tld a,h\n\tsbc d\n");
}

static void
i8080eq(void)
{
	emit("\tld a,l\n\txor e\n\tld c,a\n\tld a,h\n\txor d\n\tor c\n");
}

/* through the carry: the sign (signed) or 0 enters bit 15 */
static void
i8080shr(IrSign sign)
{
	if(sign == IR_SIGNED)
		emit("\tld a,h\n\trla\n");
	else
		emit("\tand a\n");
	emit("\tld a,h\n\trra\n\tld h,a\n\tld a,l\n\trra\n\tld l,a\n");
}

/* HL = HL * DE: the runtime's (rtsoft_mul16.s) */
static void
i8080mul(void)
{
	emit("\tcall __z80_mul16\n");
}

/* Z when bit k of HL is clear, through A */
static void
i8080bit(int k)
{
	emit("\tld a,%s\n\tand %d\n", k < 8 ? "l" : "h", 1 << (k & 7));
}

void
i8080_cpu(ZCpu *c)
{
	memset(c, 0, sizeof *c);
	c->addr = i8080addr;
	c->near = nil;
	c->enter = i8080enter;
	c->leave = i8080leave;
	c->copy = i8080copy;
	c->loop = i8080loop;
	c->sub = i8080sub;
	c->cmp = i8080cmp;
	c->eq = i8080eq;
	c->shr = i8080shr;
	c->mul = i8080mul;
	c->div = nil;
	c->bit = i8080bit;
	c->spframe = 1;
}

ZBACKEND(i8080, TARGET_ARCH_I8080);
