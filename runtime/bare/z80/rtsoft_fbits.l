/*
 * Z80 soft runtime, IEEE754 binary64: packing, unpacking and classifying a double; Inf()
 * and negation.
 * One member per operation, so a program links only the ones it uses.
 */
#include "rtsoft_bits.h"
#include "rtsoft_float.h"

void
__z80_fpack(u8 *dst, int sign, int exp, u8 *sig53)
{
	u8 *d, *s;
	int i;
	__z80_bclear8(dst);
	d = dst;
	s = sig53;
	i = 6;
	while(i){
		*d = *s;
		d = d + 1;
		s = s + 1;
		i = i - 1;
	}
	/* dst[6], sig53[6] */
	*d = (*s & 0x0f) | ((exp & 0x0f) << 4);
	d = d + 1;
	*d = ((exp >> 4) & 0x7f) | (sign ? 0x80 : 0);
}

void
__z80_funpack(u8 *a, int *sign, int *exp, u8 *sig)
{
	u8 *p, *s;
	int i;
	p = __z80_bskip(a, 7);
	*sign = (*p & 0x80) != 0;
	*exp = ((*p & 0x7f) << 4) | ((*__z80_bskip(a, 6) & 0xf0) >> 4);
	__z80_bclear8(sig);
	s = sig;
	p = a;
	i = 6;
	while(i){
		*s = *p;
		s = s + 1;
		p = p + 1;
		i = i - 1;
	}
	*s = *p & 0x0f;
	if(*exp != 0 && *exp != 0x7ff)
		*s = *s | 0x10;
}

int
__z80_fisnan(u8 *a)
{
	int sign, exp;
	u8 sig[8];
	u8 *s;
	__z80_funpack(a, &sign, &exp, sig);
	if(exp != 0x7ff)
		return 0;
	s = sig + 6;
	*s = *s & 0x0f;
	return !__z80_biszero8(sig);
}

int
__z80_fisinf(u8 *a)
{
	int sign, exp;
	u8 sig[8];
	u8 *s;
	__z80_funpack(a, &sign, &exp, sig);
	if(exp != 0x7ff)
		return 0;
	s = sig + 6;
	*s = *s & 0x0f;
	return __z80_biszero8(sig);
}

int
__z80_fiszero(u8 *a)
{
	u8 *p;
	int v;
	p = a;
	v = *p; p = p + 1;
	v = v | *p; p = p + 1;
	v = v | *p; p = p + 1;
	v = v | *p; p = p + 1;
	v = v | *p; p = p + 1;
	v = v | *p; p = p + 1;
	v = v | (*p & 0x0f); p = p + 1;
	v = v | (*p & 0x7f);
	return v == 0;
}

void
Inf(int s)
{
	u8 *p;
	__z80_bclear8(__z80_acc);
	p = __z80_accbyte(7);
	*p = 0x7f;
	p = __z80_accbyte(6);
	*p = 0xf0;
	if(s < 0){
		p = __z80_accbyte(7);
		*p = *p | 0x80;
	}
}

void
__z80_dneg(void)
{
	u8 *p;
	p = __z80_accbyte(7);
	*p = *p ^ 0x80;
}
