/*
 * Z80 soft runtime: 64-bit multiply, acc = acc * op (the low 64 bits,
 * signed or not), bit by bit with the 8080's own instructions. A
 * processor with a hardware multiply replaces this member with its
 * runtime/bare/<cpu>/rtsoft_mul.s (z180 and ez80: MLT; r800: MULUW;
 * z280: MULTUW). The backend calls it for every wide multiply.
 */
#include "rtsoft_bits.h"

void
__z80_ulmul(void)
{
	u8 a[8], b[8], r[8];
	int i;

	__z80_bcopy8(a, __z80_acc);
	__z80_bcopy8(b, __z80_op);
	__z80_bclear8(r);
	/* until the multiplier runs out of bits: a narrow value (a 32-bit
	 * long, a 16-bit int) costs its own width, not 64 steps */
	for(i = 0; i < 64 && !__z80_biszero8(b); i = i + 1){
		if(__z80_bgetbit(b, 0))
			__z80_badd8(r, r, a);
		__z80_bshl1(a);
		__z80_bshr1(b);
	}
	__z80_bcopy8(__z80_acc, r);
}
