/*
 * C float (binary32) on the Z80 family: computed as double and rounded
 * once, so each result is the correctly rounded float; conversions
 * to and from double and the integers, subnormals, overflow to
 * infinity, and ties to even. The bit patterns are checked exactly.
 * expect: 0
 */
#include <stdint.h>

union fu {
	float f;
	uint32_t u;
};

static uint32_t
bits(float f)
{
	union fu x;

	x.f = f;
	return x.u;
}

static float
fromb(uint32_t u)
{
	union fu x;

	x.u = u;
	return x.f;
}

volatile float a = 1.5f, b = 0.1f, c = 3.0f, big = 3.0e38f, tiny = 1.0e-38f;
volatile double d = 0.1, half = 1.0 + 0x1p-24, above = 1.0 + 0x1p-24 + 0x1p-40;
volatile long l = 100000L;

int
main(void)
{
	if(bits(a + b) != 0x3fcccccd)		/* 1.6f */
		return 1;
	if(bits(a * c) != 0x40900000)		/* 4.5f */
		return 2;
	if(bits(b / c) != 0x3d088889)		/* 0.033333335f */
		return 3;
	if(bits(c - a) != 0x3fc00000)		/* 1.5f */
		return 4;
	if(bits((float)d) != 0x3dcccccd)	/* 0.1 rounded to float */
		return 5;
	if((double)b != 0.100000001490116119384765625)
		return 6;
	if(bits(big * c) != 0x7f800000)	/* overflow to +inf */
		return 7;
	if(bits(tiny / c) != 0x00244bfa)	/* subnormal */
		return 8;
	if(bits((float)half) != 0x3f800000)	/* tie: to even (1.0) */
		return 9;
	if(bits((float)above) != 0x3f800001)	/* just above the tie: up */
		return 10;
	if(bits((float)l) != 0x47c35000)	/* 100000.0f */
		return 11;
	if((long)fromb(0x47c35000) != 100000L)
		return 12;
	if((int)fromb(0xc0400000) != -3)	/* -3.0f */
		return 13;
	if(bits(-a) != 0xbfc00000)
		return 14;
	if(!(b < a) || a < b || !(a == 1.5f))
		return 15;
	if(bits(fromb(0x00000001) * 2.0f) != 0x00000002)	/* the smallest subnormal */
		return 16;
	return 0;
}
