/*
 * Z80 soft runtime, IEEE754 binary64: conversions between double and the integers.
 * One member per operation, so a program links only the ones it uses.
 */
#include "rtsoft_bits.h"
#include "rtsoft_float.h"

void
__z80_u2d(void)
{
	u8 absv[8], sig[8];
	u8 *s;
	int lz, exp, i;

	__z80_bcopy8(absv, __z80_acc);
	if(__z80_biszero8(absv)){
		__z80_bclear8(__z80_acc);
		return;
	}
	lz = 0;
	while(__z80_bgetbit(absv, 63) == 0){
		__z80_bshl1(absv);
		lz = lz + 1;
	}
	exp = 63 - lz + 1023;
	for(i = 0; i < 11; i = i + 1)
		__z80_bshr1(absv);
	__z80_bcopy8(sig, absv);
	s = sig + 6;
	*s = *s & 0x0f;
	__z80_fpack(__z80_acc, 0, exp, sig);
}

void
__z80_i2d(void)
{
	int neg;
	u8 *ap;

	ap = __z80_accbyte(7);
	neg = (*ap & 0x80) != 0;
	if(neg)
		__z80_bneg8(__z80_acc);
	__z80_u2d();
	if(neg)
		__z80_dneg();
}

void
__z80_d2i(void)
{
	int sign, exp, sh, i;
	u8 sig[8];

	/* the truncated value in all 64 bits: the caller keeps its width */
	__z80_funpack(__z80_acc, &sign, &exp, sig);
	sh = exp - 1023 - 52;
	if(exp == 0x7ff || exp == 0 || sh >= 64 || sh <= -53){
		__z80_bclear8(__z80_acc);
		return;
	}
	if(sh >= 0){
		for(i = 0; i < sh; i = i + 1)
			__z80_bshl1(sig);
	}else{
		for(i = 0; i < -sh; i = i + 1)
			__z80_bshr1(sig);
	}
	if(sign)
		__z80_bneg8(sig);
	__z80_bcopy8(__z80_acc, sig);
}
