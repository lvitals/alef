/*
 * Grammar coverage (reference manual, section 8): functions returning tuples, with and without the tuple keyword (tname: ( tlist ), TUPLE ( tlist )): by memory, in RAX:RDX, and with a float eightbyte.
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
(int, byte*, byte)
func(void)
{
	return (10, "hello", 'c');
}
(int, byte*) two(void) { return (1, "one"); }
tuple(float, int) fi(void) { return (2.5, 7); }
void
main(void)
{
	int a, n, k;
	byte *str, *s;
	byte c;
	float f;

	(a, str, c) = func();
	(n, s) = two();
	(f, k) = fi();
	print("%d %s %c | %d %s | %g %d\n", a, str, c, n, s, f, k);
}
