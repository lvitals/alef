/*
 * Z80 soft runtime, IEEE754 binary32 <-> binary64. A float is computed
 * as a double: the code generator widens each float operand into
 * __z80_acc (__z80_f2d) and rounds the double result back
 * (__z80_d2f). An add, subtract, multiply or divide of two floats done
 * in double and rounded once is the correctly rounded float result.
 * One member per operation, so a program links only the ones it uses.
 */
#include "rtsoft_bits.h"
#include "rtsoft_float.h"

/* __z80_acc: the float in bytes 0-3 -> the same value as a double */
void
__z80_f2d(void)
{
	u8 sig[8];
	u8 *p, *s;
	int sign, e, exp, i;

	p = __z80_accbyte(3);
	sign = (*p >> 7) & 1;
	e = (*p & 0x7f) << 1;
	p = __z80_accbyte(2);
	e = e | ((*p >> 7) & 1);
	__z80_bclear8(sig);
	s = sig;
	p = __z80_acc;
	*s = *p;
	s = s + 1;
	p = p + 1;
	*s = *p;
	s = s + 1;
	p = p + 1;
	*s = *p & 0x7f;		/* the 23 fraction bits */
	if(e == 255) {
		/* inf or NaN: the fraction moves up, the exponent is all ones */
		for(i = 0; i < 29; i = i + 1)
			__z80_bshl1(sig);
		__z80_fpack(__z80_acc, sign, 0x7ff, sig);
		return;
	}
	if(e == 0) {
		if(__z80_biszero8(sig)) {
			__z80_bclear8(__z80_acc);
			if(sign) {
				p = __z80_accbyte(7);
				*p = 0x80;
			}
			return;
		}
		/* subnormal: normalize, the exponent going down */
		exp = 1023 - 126;
		while(__z80_bgetbit(sig, 23) == 0) {
			__z80_bshl1(sig);
			exp = exp - 1;
		}
	} else {
		exp = e - 127 + 1023;
		__z80_bsetbit(sig, 23);
	}
	for(i = 0; i < 29; i = i + 1)
		__z80_bshl1(sig);
	__z80_fpack(__z80_acc, sign, exp, sig);
}

/* sig += 1 */
static void
inc8(u8 *sig)
{
	u8 *p;
	int i;

	p = sig;
	for(i = 0; i < 8; i = i + 1) {
		*p = (*p + 1) & 255;
		if(*p != 0)
			return;
		p = p + 1;
	}
}

/* __z80_acc: a double -> the float nearest it (ties to even) in bytes
 * 0-3, the rest zero */
void
__z80_d2f(void)
{
	u8 sig[8];
	u8 *p, *s;
	int sign, exp, e, sh, i, guard, sticky, ef, b2, b3;

	__z80_funpack(__z80_acc, &sign, &exp, sig);
	if(exp == 0x7ff) {
		/* inf, or NaN (kept quiet, with the top of its payload) */
		p = __z80_bskip(sig, 6);
		*p = *p & 0x0f;
		ef = 255;
		if(!__z80_biszero8(sig)) {
			for(i = 0; i < 29; i = i + 1)
				__z80_bshr1(sig);
			__z80_bsetbit(sig, 22);
		}
	} else if(exp == 0) {
		/* zero, or a double subnormal: far below any float */
		__z80_bclear8(sig);
		ef = 0;
	} else {
		e = exp - 1023 + 127;
		if(e >= 255) {
			__z80_bclear8(sig);
			ef = 255;
		} else {
			/* 53 significant bits down to 24, or fewer when the
			 * result is subnormal; then round to nearest even */
			sh = 29;
			if(e < 1)
				sh = 29 + 1 - e;
			guard = 0;
			sticky = 0;
			for(i = 0; i < sh && i < 64; i = i + 1) {
				sticky = sticky | guard;
				guard = __z80_bgetbit(sig, 0);
				__z80_bshr1(sig);
			}
			if(guard && (sticky || __z80_bgetbit(sig, 0)))
				inc8(sig);
			if(e >= 1) {
				if(__z80_bgetbit(sig, 24)) {
					__z80_bshr1(sig);
					e = e + 1;
				}
				if(e >= 255) {
					__z80_bclear8(sig);
					ef = 255;
				} else
					ef = e;
			} else
				ef = __z80_bgetbit(sig, 23);	/* rounded up to the smallest normal */
		}
	}
	s = __z80_bskip(sig, 2);
	b2 = (*s & 0x7f) | ((ef & 1) << 7);
	b3 = (sign << 7) | ((ef >> 1) & 0x7f);
	p = __z80_acc;
	s = sig;
	*p = *s;
	p = p + 1;
	s = s + 1;
	*p = *s;
	p = p + 1;
	*p = b2;
	p = p + 1;
	*p = b3;
	for(i = 4; i < 8; i = i + 1) {
		p = p + 1;
		*p = 0;
	}
}
