/*
 * Unsigned integer → floating constant fold must treat the bits as
 * unsigned. SIZE_MAX (0xff..ffUL) lives in Node.ival as signed -1; a
 * naive `(double)ival` yields -1.0 and breaks checks like
 * `n < (lua_Number)SIZE_MAX` in real C (vix checkpos).
 */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
	double d = (double)SIZE_MAX;
	double u = (double)18446744073709551615ULL;
	double z = (double)0UL;
	double s = (double)(long)-1;
	double n;

	if (!(d > 1e18)) {
		printf("SIZE_MAX folded wrong: %a\n", d);
		return 1;
	}
	if (!(u > 1e18)) {
		printf("ULL max folded wrong: %a\n", u);
		return 2;
	}
	if (z != 0.0) {
		printf("0UL wrong: %a\n", z);
		return 3;
	}
	if (s != -1.0) {
		printf("signed -1 wrong: %a\n", s);
		return 4;
	}
	/* The vix checkpos shape for a non-negative integer position */
	n = 0.0;
	if (!(n >= 0.0 && n < d)) {
		printf("checkpos shape failed for 0\n");
		return 5;
	}
	n = 256.0;
	if (!(n >= 0.0 && n < d)) {
		printf("checkpos shape failed for 256\n");
		return 6;
	}
	return 0;
}
