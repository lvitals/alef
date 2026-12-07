/*
 * Z80 soft runtime, IEEE754 binary64: comparison.
 * One member per operation, so a program links only the ones it uses.
 */
#include "rtsoft_bits.h"
#include "rtsoft_float.h"

int
__z80_dcmp(void)
{
	int sa, sb, ea, eb;
	u8 ma[8], mb[8];
	int c;

	if(__z80_fisnan(__z80_acc) || __z80_fisnan(__z80_op))
		return -2;
	if(__z80_fiszero(__z80_acc) && __z80_fiszero(__z80_op))
		return 0;
	__z80_funpack(__z80_acc, &sa, &ea, ma);
	__z80_funpack(__z80_op, &sb, &eb, mb);
	if(sa != sb)
		return sa ? -1 : 1;
	c = __z80_bcmp_u8(__z80_acc, __z80_op);
	if(c == 0)
		return 0;
	if(sa)
		return c > 0 ? -1 : 1;
	return c < 0 ? -1 : 1;
}
