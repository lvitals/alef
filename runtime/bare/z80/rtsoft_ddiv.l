/*
 * Z80 soft runtime, IEEE754 binary64: division, rounded to nearest (ties
 * to even).
 * One member per operation, so a program links only the ones it uses.
 */
#include "rtsoft_bits.h"
#include "rtsoft_float.h"

void
__z80_ddiv(void)
{
	int sa, sb, ea, eb, exp, i, guard;
	u8 ma[8], mb[8], q[8], r[8];
	u8 *ap, *qp;

	if(__z80_fisnan(__z80_acc) || __z80_fisnan(__z80_op)){
		__z80_bclear8(__z80_acc);
		ap = __z80_accbyte(7); *ap = 0x7f;
		ap = __z80_accbyte(6); *ap = 0xf8;
		return;
	}
	if(__z80_fiszero(__z80_op)){
		if(__z80_fiszero(__z80_acc)){
			__z80_bclear8(__z80_acc);
			ap = __z80_accbyte(7); *ap = 0x7f;
			ap = __z80_accbyte(6); *ap = 0xf8;
			return;
		}
		__z80_funpack(__z80_acc, &sa, &ea, ma);
		__z80_funpack(__z80_op, &sb, &eb, mb);
		__z80_bclear8(__z80_acc);
		ap = __z80_accbyte(6); *ap = 0xf0;
		ap = __z80_accbyte(7); *ap = 0x7f | ((sa ^ sb) ? 0x80 : 0);
		return;
	}
	if(__z80_fiszero(__z80_acc)){
		__z80_funpack(__z80_acc, &sa, &ea, ma);
		__z80_funpack(__z80_op, &sb, &eb, mb);
		__z80_bclear8(__z80_acc);
		if(sa ^ sb){
			ap = __z80_accbyte(7);
			*ap = 0x80;
		}
		return;
	}
	__z80_funpack(__z80_acc, &sa, &ea, ma);
	__z80_funpack(__z80_op, &sb, &eb, mb);
	if(ea == 0x7ff){
		if(eb == 0x7ff){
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
	if(eb == 0x7ff){
		__z80_bclear8(__z80_acc);
		if(sa ^ sb){
			ap = __z80_accbyte(7);
			*ap = 0x80;
		}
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
	exp = ea - eb + 1023;
	if(__z80_bcmp_u8(ma, mb) < 0){
		__z80_bshl1(ma);
		exp = exp - 1;
	}
	__z80_bclear8(q);
	__z80_bcopy8(r, ma);
	for(i = 0; i < 53; i = i + 1){
		__z80_bshl1(q);
		if(i > 0)
			__z80_bshl1(r);
		if(__z80_bcmp_u8(r, mb) >= 0){
			__z80_bsub8(r, r, mb);
			qp = q;
			*qp = *qp | 1;
		}
	}
	/* one bit more (guard) and whether a remainder is left (sticky):
	 * the quotient rounded to nearest, ties to even */
	__z80_bshl1(r);
	guard = __z80_bcmp_u8(r, mb) >= 0;
	if(guard)
		__z80_bsub8(r, r, mb);
	if(guard && (!__z80_biszero8(r) || (*q & 1))){
		u8 one[8];

		__z80_bclear8(one);
		*one = 1;
		__z80_badd8(q, q, one);
		if(__z80_bgetbit(q, 53)){
			__z80_bshr1(q);
			exp = exp + 1;
		}
	}
	qp = q + 6;
	if((*qp & 0x10) == 0){
		while(!__z80_biszero8(q) && (*qp & 0x10) == 0){
			__z80_bshl1(q);
			exp = exp - 1;
		}
	}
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
	qp = q + 6;
	*qp = *qp & 0x0f;
	__z80_fpack(__z80_acc, sa ^ sb, exp, q);
}
