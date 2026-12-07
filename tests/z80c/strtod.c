/*
 * strtod on the Z80 family: decimal digits past a 16-bit int's powers of
 * ten (floatscan's), exponents, and the correctly rounded double. The
 * 8080's code is larger than a CP/M program has room for, with the
 * scanner.
 * expect: 0
 * not: 8080
 */
#include <stdlib.h>

static const char *v[] = { "150", "2", "0.5", "3.25", "1.5e2", "1e3", "12345.678", "0.1",
	"-2.5e-3", "123456789012345678", 0 };
static const double w[] = { 150.0, 2.0, 0.5, 3.25, 150.0, 1000.0, 12345.678, 0.1,
	-2.5e-3, 123456789012345678.0 };

int main(void)
{
	char *end;
	int i;

	for (i = 0; v[i]; i++)
		if (strtod(v[i], 0) != w[i])
			return i + 1;
	if (strtod("7.5xyz", &end) != 7.5 || *end != 'x')
		return 20;
	return 0;
}
