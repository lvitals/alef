/*
 * Z80 soft runtime: 64-bit integer division (add, subtract, negate:
 * rtsoft_ladd.l; compare: rtsoft_lcmp.l; multiply: rtsoft_mul.l; the
 * unsigned division's entry: rtsoft_udiv.l - both replaceable by a
 * processor's own runtime/bare/<cpu>/*.s).  The Z80 backend (its IR
 * selector, alef-cc/backend/8080/select.c) calls these for every wide
 * add/sub/mul/div/mod and also for 16-bit div/mod, so nothing here may
 * use `*`, `/` or `%` itself. Split out of the old monolithic rtsoft.l
 * so a z80 binary using `long` but never `double` doesn't also pull
 * in rtsoft_float.l's IEEE754 soft-float code.
 */
#include "rtsoft_bits.h"

void __z80_uldiv(void);	/* rtsoft_udiv */

/* Unsigned 64-bit divide, bit by bit: acc = acc / op, remainder in tmp.
 * __z80_uldiv (rtsoft_udiv) calls it, or a processor's own division
 * where the divisor does not suit the hardware. */
void
__z80_uldivbits(void)
{
	u8 q[8], r[8], n[8], d[8];
	u8 *p;
	int i, top;

	__z80_bcopy8(n, __z80_acc);
	__z80_bcopy8(d, __z80_op);
	__z80_bclear8(q);
	__z80_bclear8(r);
	if(__z80_biszero8(d)){
		__z80_bclear8(__z80_acc);
		return;
	}
	/* from the dividend's top non-zero byte: a 32-bit long (or a 16-bit
	 * int) widened to 64 bits costs its own width, not 64 steps */
	p = __z80_bskip(n, 7);
	top = 7;
	while(top > 0 && *p == 0){
		p = p - 1;
		top = top - 1;
	}
	for(i = top * 8 + 7; i >= 0; i = i - 1){
		__z80_bshl1(r);
		if(__z80_bgetbit(n, i)){
			u8 *rp;
			rp = r;
			*rp = *rp | 1;
		}
		if(__z80_bcmp_u8(r, d) >= 0){
			__z80_bsub8(r, r, d);
			__z80_bsetbit(q, i);
		}
	}
	__z80_bcopy8(__z80_acc, q);
	__z80_bcopy8(__z80_tmp, r);
}

void
__z80_ulmod(void)
{
	__z80_uldiv();
	__z80_bcopy8(__z80_acc, __z80_tmp);
}

/* Signed divide/mod — truncate toward zero (C99). */
void
__z80_ldiv(void)
{
	int nneg, dneg;
	u8 *ap, *bp;

	ap = __z80_accbyte(7);
	bp = __z80_opbyte(7);
	nneg = (*ap & 0x80) != 0;
	dneg = (*bp & 0x80) != 0;
	if(nneg)
		__z80_bneg8(__z80_acc);
	if(dneg)
		__z80_bneg8(__z80_op);
	__z80_uldiv();
	if(nneg != dneg)
		__z80_bneg8(__z80_acc);
}

void
__z80_lmod(void)
{
	int nneg;
	u8 *ap, *bp;

	ap = __z80_accbyte(7);
	bp = __z80_opbyte(7);
	nneg = (*ap & 0x80) != 0;
	if(nneg)
		__z80_bneg8(__z80_acc);
	if((*bp & 0x80) != 0)
		__z80_bneg8(__z80_op);
	__z80_ulmod();
	if(nneg)
		__z80_bneg8(__z80_acc);
}
