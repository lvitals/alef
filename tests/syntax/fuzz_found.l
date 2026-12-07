/*
 * Bugs the differential fuzzer (make fuzz) found, one check each, run
 * through both backends:
 *  - `x op= y` on a byte/sint/usint: the C route emitted a cast as the
 *    left operand (`((int)b) -= k`), which is no C lvalue;
 *  - `b >>= k` on a byte: native loaded the byte without clearing the
 *    rest of the register, then shifted 32 bits (200 >>= 3 gave 185);
 *  - a folded `(uint)65535` printed as a C int by the C route, so
 *    `65535 << 31` overflowed and the next `>>` spread the sign bit;
 *  - `x + big` as a call argument: native used `sub r, imm32` with a
 *    constant that does not fit 32 bits and lost its high half;
 *  - `if(constant)`: the front end's own `.labN` labels reached the C
 *    route as they were, and no C identifier starts with a dot.
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>

void
p64(ulint v)
{
	print("%x %x\n", (uint)(v >> 32), (uint)v);
}

void
main(void)
{
	byte b, *pb, ab[2];
	sint s;
	usint u;
	int k;
	uint p, sh;
	ulint x;

	k = 3;
	b = 200;	b += k;		print("%d ", (int)b);
	b = 200;	b -= k;		print("%d ", (int)b);
	b = 200;	b *= k;		print("%d ", (int)b);
	b = 200;	b /= k;		print("%d ", (int)b);
	b = 200;	b %= k;		print("%d ", (int)b);
	b = 200;	b &= k;		print("%d ", (int)b);
	b = 200;	b |= k;		print("%d ", (int)b);
	b = 200;	b ^= k;		print("%d ", (int)b);
	b = 200;	b <<= k;	print("%d ", (int)b);
	b = 200;	b >>= k;	print("%d\n", (int)b);
	s = -200;	s *= k;		print("%d ", (int)s);
	s = -200;	s >>= k;	print("%d ", (int)s);
	u = 60000;	u += 6000;	print("%d ", (int)u);
	u = 60000;	u >>= k;	print("%d\n", (int)u);
	pb = &b;
	b = 16;		*pb >>= 1;	print("%d ", (int)b);
	ab[1] = 255;	ab[1] >>= k;	print("%d ", (int)ab[1]);
	ab[k-2] += 10;			print("%d\n", (int)ab[1]);

	p = 31;
	sh = 31;
	print("%d\n", (int)((((uint)65535) << (p & 31)) >> sh));

	k = -5;
	x = (ulint)k;
	p64(x + ((ulint)0x3c4d5e7009abcdea));
	p64(x - ((ulint)0x3c4d5e7009abcdea));
	p64(((ulint)0x3c4d5e7009abcdea) + x);

	if(((uint)12345) & 1)
		print("odd\n");
	else
		print("even\n");
}
