/* GNU __int128 / unsigned __int128 (__int128_t, __uint128_t): arithmetic,
 * shifts, comparisons, conversions to and from integers and double,
 * ++/--, op=, struct members, arguments and results. The output is
 * printed as hex halves and must match gcc's. */
#include <stdio.h>


#define EXPECTED 0xa42195fdf2b2ff1dULL	/* gcc 16 -O0, x86-64 */
typedef unsigned __int128 u128;
typedef __int128 s128;

struct acc { char tag; s128 sum; };

/* static initializers: sign-extended into the high half */
s128 gneg = -5;
u128 gpos = 7;
static const s128 gtab[3] = { 1, -2, 3 };
struct acc gacc = { 'g', -3 };

static unsigned long long hash = 1469598103934665603ULL;	/* FNV-1a over every put() */

static void
put(const char *what, u128 v)
{
	unsigned long long w[2];
	int i;

	w[0] = (unsigned long long)(v >> 64);
	w[1] = (unsigned long long)v;
	printf("%s %016llx%016llx\n", what, w[0], w[1]);
	for(i = 0; i < 16; i++){
		hash ^= (w[i / 8] >> (i % 8 * 8)) & 0xff;
		hash *= 1099511628211ULL;
	}
}

static u128
mulmod(u128 a, u128 b, u128 m)
{
	return a * b % m;
}

static s128
fact(int n)
{
	s128 r = 1;
	int i;

	for(i = 2; i <= n; i++)
		r *= i;
	return r;
}

int
main(void)
{
	u128 a, b, x;
	s128 s, t;
	__uint128_t u = 1;
	__int128_t neg = -5;
	struct acc c = { 'x', 0 };
	int i;
	double d;

	a = ((u128)0x0123456789abcdefULL << 64) | 0xfedcba9876543210ULL;
	b = 0xffffffffffffffffULL;
	put("a", a);
	put("a+b", a + b);
	put("a-b", a - b);
	put("a*b", a * b);
	put("a/b", a / b);
	put("a%b", a % b);
	put("a/7", a / 7);
	put("a&b", a & b);
	put("a|b<<3", a | b << 3);
	put("a^b", a ^ b);
	put("~a", ~a);
	put("-a", -a);
	put("a>>65", a >> 65);
	put("a<<100", a << 100);
	put("u<<127", u << 127);
	s = -((s128)1 << 100);
	put("s", (u128)s);
	put("s>>3", (u128)(s >> 3));
	put("s/1000", (u128)(s / 1000));
	put("s%1000", (u128)(s % 1000));
	put("neg*neg", (u128)(neg * neg));
	put("20!", (u128)fact(20));
	put("30!", (u128)fact(30));
	put("mulmod", mulmod(a, a, 1000000007));
	printf("cmp %d %d %d %d %d %d\n", a > b, a < b, s < 0, (u128)s > a, a == a, a != b);
	printf("to int %d %lld %llu\n", (int)neg, (long long)s, (unsigned long long)a);
	d = (double)a;
	printf("to double %.6e %.6e\n", d, (double)s);
	x = (u128)1.5e30;
	put("from double", x);
	t = (s128)-2.5e20;
	put("from -double", (u128)t);
	for(i = 0; i < 70; i++){
		c.sum += (s128)1 << i;
		u++;
	}
	c.sum--;
	put("sum", (u128)c.sum);
	put("u", u);
	x = a;
	x >>= 4;
	x *= 3;
	x -= 1;
	put("x", x);
	printf("bool %d %d %d\n", !x, x && neg, (u128)0 ? 1 : 2);
	if(a)
		printf("if ok\n");
	put("gneg", (u128)gneg);
	put("gpos", gpos);
	put("gtab1", (u128)gtab[1]);
	put("gacc", (u128)gacc.sum);
	printf("hash %016llx\n", hash);
	/* the hash of gcc's own output for the same program */
	return !(hash == EXPECTED && a > b && s < 0 && (u128)s > a && (int)neg == -5 &&
		(long long)s == 0 && !x == 0 && (x && neg) == 1);
}
