/* C idioms from zlib that alefc mis-handled:
 *  - `check` is an Alef keyword but a plain identifier in C (inflate.h);
 *  - `unsigned const char *q` puts a qualifier between the sign keyword
 *    and the base type (gzread.c);
 *  - `((unsigned)-1 >> 2) + 1` must fold with a 32-bit `unsigned`
 *    (gzwrite.c's `max` folded to 0 and gz_comp() spun forever);
 *  - `(unsigned long long)(unsigned)x` must clear bits 63:32 and
 *    `(double)u32` must be unsigned (SQLite's sqlite3Multiply128()). */
#include <stdio.h>

struct state { unsigned long check; };

static unsigned long long lo32(unsigned long long x)
{
	unsigned long long a0 = (unsigned)x;
	return a0;
}

int main(void)
{
	struct state s;
	unsigned char buf[2] = { 7, 9 };
	unsigned const char *q = buf;
	unsigned max = ((unsigned)-1 >> 2) + 1;
	unsigned long long x = 0xcccccccccccccccdULL;
	unsigned u = 3000000000u;
	int check = 3;
	signed char sc = (signed char)0x1ff;

	s.check = 5;
	if (s.check + check != 8 || q[1] != 9) {
		printf("check/qual: bad\n");
		return 1;
	}
	if (max != 0x40000000u) {
		printf("fold: max=%u want %u\n", max, 0x40000000u);
		return 1;
	}
	if ((int)0xffffffffu != -1 || sc != -1) {
		printf("fold-signed: bad\n");
		return 1;
	}
	if (lo32(x) != 0xcccccccdULL || ((unsigned long long)(unsigned)x >> 32) != 0) {
		printf("narrow-widen: %llx\n", lo32(x));
		return 1;
	}
	if ((double)u != 3000000000.0) {
		printf("u32->double: %f\n", (double)u);
		return 1;
	}
	printf("ok\n");
	return 0;
}
