/* musl libm idioms alefc mis-compiled:
 *  - a local aggregate member named like a parameter hid the parameter
 *    for the rest of the function (__DOUBLE_BITS(double __f) with
 *    `union {double __f; ...}`: isnan() was always 0);
 *  - a compound literal's initializer, evaluated mid-expression,
 *    clobbered an operand already live in a scratch register
 *    (log2()'s `ix - LO < HI - LO` with asuint64() literals);
 *  - char/short -> double converted the whole register after a byte
 *    load (SQLite date.c's `ms*10.0 + *zDate - '0'`). */
#include <stdio.h>
#include <math.h>

typedef unsigned long long u64;
#define AU(f) ((union {double _f; u64 _i;}){f})._i

static u64 bits(double f)
{
	union {double f; u64 i;} u;
	u.f = f;
	return u.i;
}

static long keep(long f)
{
	struct {long f;} u;
	u.f = 1;
	return f;
}

static volatile double vnan_src = 0.0;

static double digits(const char *z)
{
	double ms = 0.0;

	while (*z >= '0' && *z <= '9')
		ms = ms * 10.0 + *z++ - '0';
	return ms;
}

static long double widen(signed char c, short s)
{
	long double r = 1.0L;
	return r + c + s;
}

int main(void)
{
	double z = vnan_src, n = z / z;
	u64 ix = 0x4020000000000000ULL, b = AU(1.5);
	double d = 2.0;

	if (bits(1.5) != 0x3ff8000000000000ULL || keep(7) != 7) {
		printf("member-shadow: %llx %ld\n", bits(1.5), keep(7));
		return 1;
	}
	if (!isnan(n) || isnan(1.0)) {
		printf("isnan: bad\n");
		return 1;
	}
	if (ix - AU(1.0) < b - AU(1.0) ||
	    0x30000000000000ULL < AU(1.5) - AU(1.0)) {
		printf("comma-spill: bad\n");
		return 1;
	}
	if (d + ((union {u64 i; double f;}){0x3ff0000000000000ULL}).f != 3.0) {
		printf("comma-spill-float: bad\n");
		return 1;
	}
	if (log2(8.0) != 3.0 || !isnan(log2(-100.0))) {
		printf("log2: %g %g\n", log2(8.0), log2(-100.0));
		return 1;
	}
	if (digits("432") != 432.0 || widen(-5, -300) != -304.0L) {
		printf("narrow->float: %g %Lg\n", digits("432"), widen(-5, -300));
		return 1;
	}
	printf("ok\n");
	return 0;
}
