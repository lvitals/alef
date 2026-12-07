/*
 * double -> integer conversions keep every bit of the truncated value:
 * 32- and 64-bit results, negative ones, and the unsigned range above
 * the signed one (musl's printf converts its digits this way).
 * expect: 0
 */
#include <stdint.h>

volatile double big = 3000000000.0, neg = -123456.75, huge = 1.5e18,
	frac = 0.999, two63 = 9223372036854775808.0;

int
main(void)
{
	if((uint32_t)big != 3000000000UL)
		return 1;
	if((long)neg != -123456L)
		return 2;
	if((int32_t)neg != -123456L)
		return 3;
	if((long long)huge != 1500000000000000000LL)
		return 4;
	if((int)frac != 0)
		return 5;
	if((uint64_t)two63 != 0x8000000000000000ULL)
		return 6;
	if((int)(neg / 4.0) != -30864)		/* -30864.1875, in int's range */
		return 7;
	return 0;
}
