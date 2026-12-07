/*
 * Z80 soft runtime, IEEE754 binary64: addition and subtraction, rounded
 * to nearest (ties to even).
 * One member per operation, so a program links only the ones it uses.
 */
#include "rtsoft_bits.h"
#include "rtsoft_float.h"

void
__z80_dadd(void)
{
	int sa, sb, ea, eb, sign, exp, diff, i, sticky, g;
	u8 ma[8], mb[8], z[8], ta[8], tb[8];
	u8 *ap, *zp;

	if(__z80_fisnan(__z80_acc) || __z80_fisnan(__z80_op)){
		__z80_bclear8(__z80_acc);
		ap = __z80_accbyte(7); *ap = 0x7f;
		ap = __z80_accbyte(6); *ap = 0xf8;
		return;
	}
	if(__z80_fisinf(__z80_acc)){
		if(__z80_fisinf(__z80_op)){
			__z80_funpack(__z80_acc, &sa, &ea, ma);
			__z80_funpack(__z80_op, &sb, &eb, mb);
			if(sa != sb){
				__z80_bclear8(__z80_acc);
				ap = __z80_accbyte(7); *ap = 0x7f;
				ap = __z80_accbyte(6); *ap = 0xf8;
			}
		}
		return;
	}
	if(__z80_fisinf(__z80_op)){
		__z80_bcopy8(__z80_acc, __z80_op);
		return;
	}
	if(__z80_fiszero(__z80_acc)){
		if(__z80_fiszero(__z80_op)){
			__z80_funpack(__z80_acc, &sa, &ea, ma);
			__z80_funpack(__z80_op, &sb, &eb, mb);
			__z80_bclear8(__z80_acc);
			if(sa & sb){
				ap = __z80_accbyte(7);
				*ap = 0x80;
			}
			return;
		}
		__z80_bcopy8(__z80_acc, __z80_op);
		return;
	}
	if(__z80_fiszero(__z80_op))
		return;
	__z80_funpack(__z80_acc, &sa, &ea, ma);
	__z80_funpack(__z80_op, &sb, &eb, mb);
	if(ea == 0) ea = 1;
	if(eb == 0) eb = 1;
	__z80_bcopy8(ta, ma); __z80_bcopy8(tb, mb);
	if(ea < eb){
		int t; u8 u[8];
		t = sa; sa = sb; sb = t;
		t = ea; ea = eb; eb = t;
		__z80_bcopy8(u, ta); __z80_bcopy8(ta, tb); __z80_bcopy8(tb, u);
	}
	diff = ea - eb;
	if(diff > 57){
		/* b is below a's last bit's half: a, as it is */
		__z80_fpack(__z80_acc, sa, ea, ta);
		ap = __z80_accbyte(6);
		zp = ta + 6;
		*ap = (*ap & 0xf0) | (*zp & 0x0f);
		return;
	}
	/* three bits below the 53: guard, round and the sticky one, which
	 * keeps whatever the alignment shifts out */
	for(i = 0; i < 3; i = i + 1){
		__z80_bshl1(ta);
		__z80_bshl1(tb);
	}
	sticky = 0;
	for(i = 0; i < diff; i = i + 1){
		sticky = sticky | __z80_bgetbit(tb, 0);
		__z80_bshr1(tb);
	}
	if(sticky)
		__z80_bsetbit(tb, 0);
	exp = ea;
	if(sa == sb){
		__z80_badd8(z, ta, tb);
		sign = sa;
		if(__z80_bgetbit(z, 56)){
			sticky = __z80_bgetbit(z, 0);
			__z80_bshr1(z);
			if(sticky)
				__z80_bsetbit(z, 0);
			exp = exp + 1;
		}
	}else{
		if(__z80_bcmp_u8(ta, tb) >= 0){
			__z80_bsub8(z, ta, tb);
			sign = sa;
		}else{
			__z80_bsub8(z, tb, ta);
			sign = sb;
		}
		if(__z80_biszero8(z)){
			__z80_bclear8(__z80_acc);
			return;
		}
		/* normalize; at the smallest exponent the result is subnormal */
		while(__z80_bgetbit(z, 55) == 0 && exp > 1){
			__z80_bshl1(z);
			exp = exp - 1;
		}
	}
	/* round to nearest, ties to even */
	g = 0;
	zp = z;
	g = *zp & 7;
	for(i = 0; i < 3; i = i + 1)
		__z80_bshr1(z);
	if(g > 4 || (g == 4 && __z80_bgetbit(z, 0))){
		u8 one[8];

		__z80_bclear8(one);
		__z80_bsetbit(one, 0);
		__z80_badd8(z, z, one);
		if(__z80_bgetbit(z, 53)){
			__z80_bshr1(z);
			exp = exp + 1;
		}
	}
	if(__z80_bgetbit(z, 52) == 0)
		exp = 0;	/* subnormal (or zero) */
	if(exp >= 0x7ff){
		__z80_bclear8(__z80_acc);
		ap = __z80_accbyte(6); *ap = 0xf0;
		ap = __z80_accbyte(7); *ap = 0x7f | (sign ? 0x80 : 0);
		return;
	}
	zp = z + 6;
	*zp = *zp & 0x0f;
	__z80_fpack(__z80_acc, sign, exp, z);
}

void
__z80_dsub(void)
{
	u8 *p;
	p = __z80_opbyte(7);
	*p = *p ^ 0x80;
	__z80_dadd();
}
