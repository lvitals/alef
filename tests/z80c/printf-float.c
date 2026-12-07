/*
 * printf's floating point (fmt_fp.c, linked because a double is passed
 * to a variadic function) on the Z80 family: %f %e %g %a, flags, width
 * and precision, infinities - exact digits, rounded to nearest. The exit
 * code is the first wrong case, 0 when all hold. The 8080's code is
 * larger than a CP/M program has room for, with the formatter.
 * expect: 0
 * not: 8080
 */
#include <stdio.h>
#include <string.h>

static int n;

#define T(want, ...) do { \
	char b[96]; \
	n++; \
	snprintf(b, sizeof b, __VA_ARGS__); \
	if (strcmp(b, want) != 0) \
		return n; \
} while (0)

int main(void)
{
	T("3.250000 0.667 1.234568e+04 0.0001 1e+20 2", "%f %.3f %e %g %g %.0f",
		3.25, 2.0/3.0, 12345.678, 0.0001, 1e20, 2.5);
	T("    3.14|3.14    |-0003.14|+1.2e+03", "%8.2f|%-8.2f|%08.2f|%+.1e",
		3.14159, 3.14159, -3.14159, 1234.5);
	T("inf -inf", "%f %f", 1.0/0.0, -1.0/0.0);
	T("0x1.8p+1 1.000000e-300 123456789012345680", "%a %e %.0f",
		3.0, 1e-300, 1.2345678901234568e17);
	return 0;
}
