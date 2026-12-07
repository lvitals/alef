/*
 * sscanf from the C library (alef/libc) on the Z80 family: integers of
 * every length and base, strings, characters, scansets, %n, and a
 * conversion that does not match. No floating point is scanned here, so
 * the scanner's (scanf_fp.c) stays out of the program. On the 8080 the
 * program is at the edge of a CP/M program's room, past it by a few
 * bytes.
 * expect: 0
 * not: 8080
 */
#include <stdio.h>
#include <string.h>

int main(void)
{
	int a, b, n;
	long l;
	unsigned long u;
	long long ll;
	short h;
	char w[16], c, set[16];

	if (sscanf("12 -34 word", "%d %d %15s", &a, &b, w) != 3 || a != 12 || b != -34 ||
	    strcmp(w, "word") != 0)
		return 1;
	if (sscanf("-123456 4000000000 -9000000000", "%ld %lu %lld", &l, &u, &ll) != 3 ||
	    l != -123456L || u != 4000000000UL || ll != -9000000000LL)
		return 2;
	if (sscanf("ff 0x1F 017 -5", "%x %i %o %hd", &a, &b, &n, &h) != 4 ||
	    a != 255 || b != 31 || n != 15 || h != -5)
		return 3;
	if (sscanf("abc123 z", "%[a-z]%d %c%n", set, &a, &c, &n) != 3 ||
	    strcmp(set, "abc") != 0 || a != 123 || c != 'z' || n != 8)
		return 4;
	if (sscanf("12 x", "%d %d", &a, &b) != 1)
		return 5;
	return 0;
}
