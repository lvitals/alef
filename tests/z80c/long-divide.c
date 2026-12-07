/* 32- and 64-bit division and remainder, signed (truncated toward zero,
 * the remainder with the dividend's sign) and unsigned: small and wide
 * values, a divisor past the dividend, a zero dividend, and q*d + r == n
 * expect: 0
 */
typedef unsigned long u32;
typedef long i32;
typedef unsigned long long u64;
typedef long long i64;

static volatile i32 sn[] = { 0, 7, -7, 100000, -100000, 2147483647L, -2147483647L - 1, 12345678L };
static volatile i32 sd[] = { 1, -1, 3, -3, 7, 65536L, -100001L, 2147483647L };
static volatile u64 wn[] = { 0, 1, 0xFFFFFFFFFFFFFFFFULL, 0x123456789ABCDEF0ULL, 1000000000000ULL };
static volatile u64 wd[] = { 1, 3, 10, 0xFFFFFFFFULL, 0x100000000ULL, 999999999999ULL };

int
main(void)
{
	int i, j;

	for(i = 0; i < 8; i++)
		for(j = 0; j < 8; j++) {
			i32 n = sn[i], d = sd[j], q = n / d, r = n % d;

			if(n == -2147483647L - 1 && d == -1)
				continue;	/* overflow: undefined */
			if(q * d + r != n)
				return 1;
			if(r != 0 && (r < 0) != (n < 0))
				return 2;
			if((r < 0 ? -r : r) >= (d < 0 ? -d : d))
				return 3;
			if((u32)n / (u32)d * (u32)d + (u32)n % (u32)d != (u32)n)
				return 4;
		}
	for(i = 0; i < 5; i++)
		for(j = 0; j < 6; j++) {
			u64 n = wn[i], d = wd[j], q = n / d, r = n % d;
			i64 sn2 = (i64)n, sd2 = (i64)d;

			if(q * d + r != n || r >= d)
				return 5;
			if(sd2 != 0 && !(sn2 == (i64)0x8000000000000000ULL && sd2 == -1) &&
			   (sn2 / sd2) * sd2 + sn2 % sd2 != sn2)
				return 6;
		}
	if(100000L / 7 != 14285 || -100000L / 7 != -14285 || -100000L % 7 != -5 ||
	   100000L % -7 != 5 || 4000000000UL / 3 != 1333333333UL || 4000000000UL % 7 != 3)
		return 7;
	return 0;
}
