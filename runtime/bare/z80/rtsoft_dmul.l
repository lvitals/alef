/*
 * Z80 soft runtime, IEEE754 binary64: multiplication, rounded to nearest
 * (ties to even).
 * One member per operation, so a program links only the ones it uses.
 */
#include "rtsoft_bits.h"
#include "rtsoft_float.h"

void
__z80_dmul(void)
{
	int sa, sb, ea, eb, exp, i, j, nshift, guard, sticky;
	u8 ma[8], mb[8], r[16], a[8];
	u8 *rp, *ap;

	if(__z80_fisnan(__z80_acc) || __z80_fisnan(__z80_op)){
		__z80_bclear8(__z80_acc);
		ap = __z80_accbyte(7); *ap = 0x7f;
		ap = __z80_accbyte(6); *ap = 0xf8;
		return;
	}
	__z80_funpack(__z80_acc, &sa, &ea, ma);
	__z80_funpack(__z80_op, &sb, &eb, mb);
	if(ea == 0x7ff || eb == 0x7ff){
		if((ea == 0 && __z80_fiszero(__z80_acc)) || (eb == 0 && __z80_fiszero(__z80_op))){
			__z80_bclear8(__z80_acc);
			ap = __z80_accbyte(7); *ap = 0x7f;
			ap = __z80_accbyte(6); *ap = 0xf8;
			return;
		}
		__z80_bclear8(__z80_acc);
		ap = __z80_accbyte(6); *ap = 0xf0;
		ap = __z80_accbyte(7); *ap = 0x7f | ((sa ^ sb) ? 0x80 : 0);
		return;
	}
	if(ea == 0 || eb == 0){
		__z80_bclear8(__z80_acc);
		if(sa ^ sb){
			ap = __z80_accbyte(7);
			*ap = 0x80;
		}
		return;
	}
	exp = ea + eb - 1023;
	rp = r;
	i = 16;
	while(i){
		*rp = 0;
		rp = rp + 1;
		i = i - 1;
	}
	for(i = 0; i < 7; i = i + 1){
		/* a byte product and its carries reach 0xFFFF: unsigned, as an
		 * int of 16 bits would make it negative and >> sign-extend it */
		uint carry;
		u8 *mai, *mbj;
		carry = 0;
		mai = __z80_bskip(ma, i);
		for(j = 0; j < 7; j = j + 1){
			uint s;
			mbj = __z80_bskip(mb, j);
			rp = __z80_bskip(r, i + j);
			s = *rp + (*mai)*(*mbj) + carry;
			*rp = s & 255;
			carry = s >> 8;
		}
		rp = __z80_bskip(r, i + 7);
		*rp = *rp + carry;
	}
	/* two 53-bit significands: a product of 105 or 106 bits, its top
	 * bit 104 or 105 (bit 0 or 1 of byte 13), down to 53 bits; the
	 * last bit shifted out (guard) and the or of the others (sticky)
	 * round it to nearest, ties to even */
	rp = __z80_bskip(r, 13);
	nshift = 52;
	if(*rp & 0x02){
		nshift = 53;
		exp = exp + 1;
	}
	guard = 0;
	sticky = 0;
	for(i = 0; i < nshift; i = i + 1){
		int c, n;
		u8 *q;
		sticky = sticky | guard;
		guard = *r & 1;
		c = 0;
		q = __z80_bskip(r, 15);
		j = 16;
		while(j){
			n = *q & 1;
			*q = (*q >> 1) | (c << 7);
			c = n;
			q = q - 1;
			j = j - 1;
		}
	}
	__z80_bclear8(a);
	ap = a;
	rp = r;
	i = 7;
	while(i){
		*ap = *rp;
		ap = ap + 1;
		rp = rp + 1;
		i = i - 1;
	}
	if(guard && (sticky || (*a & 1))){
		u8 one[8];

		__z80_bclear8(one);
		*one = 1;
		__z80_badd8(a, a, one);
		if(__z80_bgetbit(a, 53)){
			__z80_bshr1(a);
			exp = exp + 1;
		}
	}
	ap = a + 6;
	*ap = *ap & 0x0f;
	if(exp >= 0x7ff){
		__z80_bclear8(__z80_acc);
		ap = __z80_accbyte(6); *ap = 0xf0;
		ap = __z80_accbyte(7); *ap = 0x7f | ((sa ^ sb) ? 0x80 : 0);
		return;
	}
	if(exp <= 0){
		__z80_bclear8(__z80_acc);
		if(sa ^ sb){
			ap = __z80_accbyte(7);
			*ap = 0x80;
		}
		return;
	}
	__z80_fpack(__z80_acc, sa ^ sb, exp, a);
}
