/*
 * The soft runtime's double addition, multiplication and division round
 * to nearest, ties to even (printf's digits depend on it): the results'
 * bit patterns, exactly.
 * expect: 0
 */
#include <stdint.h>

volatile double big = 9007199254740992.0, h = 0.5, one5 = 1.5, one = 1.0,
	two = 2.0, three = 3.0, five = 5.0, seven = 7.0, ten = 10.0, third = 1.0 / 3.0;

static uint64_t bits(double d)
{
	union { double d; uint64_t u; } x;

	x.d = d;
	return x.u;
}

int main(void)
{
	if (big + one5 != 9007199254740994.0) return 1;	/* above the tie: up */
	if (big + h != 9007199254740992.0) return 2;		/* tie: even */
	if (big + one != 9007199254740992.0) return 3;		/* tie: even */
	if (third * three != 1.0) return 4;
	if (one + 0x1p-53 + 0x1p-53 != 1.0) return 5;
	if (one + 0x1.8p-53 != 1.0 + 0x1p-52) return 6;
	if (bits(0.1 * one + 0.2 * one) != 0x3fd3333333333334ULL) return 7;
	if (bits(one / three) != 0x3fd5555555555555ULL) return 8;
	if (bits(two / three) != 0x3fe5555555555555ULL) return 9;
	if (bits(ten / three) != 0x400aaaaaaaaaaaabULL) return 10;
	if (bits(one / ten) != 0x3fb999999999999aULL) return 11;
	if (bits(five / seven) != 0x3fe6db6db6db6db7ULL) return 12;
	if (bits(third * ten) != 0x400aaaaaaaaaaaaaULL) return 13;
	return 0;
}
