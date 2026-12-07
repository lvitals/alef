/*
 * Z80 soft runtime: 64-bit integer add, subtract, negate and complement
 * on __z80_acc/__z80_op - a member of their own, so a program whose wide
 * integers are only added does not carry the division.
 */
#include "rtsoft_bits.h"

void
__z80_ladd(void)
{
	__z80_badd8(__z80_acc, __z80_acc, __z80_op);
}

void
__z80_lsub(void)
{
	__z80_bsub8(__z80_acc, __z80_acc, __z80_op);
}

void
__z80_lneg(void)
{
	__z80_bneg8(__z80_acc);
}

void
__z80_lnot(void)
{
	__z80_bnot8(__z80_acc);
}
