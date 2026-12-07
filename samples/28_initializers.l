/*
 * Initializers (reference manual 4.4): only declarations at file scope
 * may be initialized, with a constant expression or a braced list -
 * one level of braces per level of nesting. Anything left out is
 * zero. A bracketed index `[i] v` initializes a sparse array element;
 * later elements without an index carry on from there. An omitted
 * dimension is sized to fit the initializer. adt members are
 * initialized like an aggr's, the function members being skipped.
 *
 * Constants (1.5): decimal, 0x hexadecimal and 0 octal integers;
 * character constants, with the escapes \0 \n \r \t \b \f \a \v \\ \"
 * (and \'); floating constants with an optional exponent; strings,
 * NUL-terminated; and rune strings $"...", arrays of usint.
 */
#include <alef.h>

aggr Point {
	int	x;
	int	y;
};

aggr Rect {
	Point	min;
	Point	max;
};

adt Counter {
extern	int	n;
	int	step;
	void	bump(*Counter);
};

int	answer = 42;
float	ratio = 2.5e-1;
byte	*greeting = "hello";
int	primes[] = { 2, 3, 5, 7, 11, 13 };	/* dimension from the list */
Point	origin;					/* all zero */
Rect	box = { { 1, 2 }, { 30, 40 } };	/* braces per nesting level */
Point	pts[3] = { { 1, 1 }, { 2, 4 } };	/* pts[2] is zero */
Counter	ctr = { 10, 5 };			/* bump() is skipped */
int	grid[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
byte	upper[256] = {
	['a']	'A',		/* element 97 */
	['a'+1]	'B',		/* element 98 */
		'C',		/* no index: element 99 */
};
int	ints[] = { 255, 0xFF, 0377, 'A', '\n', '\\', '\0' };
float	floats[] = { 1e3, 1.5E2, .25, 5., 3e-2 };

void
Counter.bump(Counter *c)
{
	c->n += c->step;
}

void
main(void)
{
	int i;
	usint *r;

	print("answer=%d ratio=%g greeting=%s\n", answer, ratio, greeting);
	print("primes (%d):", sizeof primes / sizeof primes[0]);
	for(i = 0; i < sizeof primes / sizeof primes[0]; i++)
		print(" %d", primes[i]);
	print("\n");
	print("origin=(%d,%d)\n", origin.x, origin.y);
	print("box=(%d,%d)-(%d,%d)\n", box.min.x, box.min.y, box.max.x, box.max.y);
	for(i = 0; i < 3; i++)
		print("pts[%d]=(%d,%d)\n", i, pts[i].x, pts[i].y);
	ctr.bump();
	print("ctr.n=%d\n", ctr.n);
	print("grid[1][2]=%d\n", grid[1][2]);
	print("upper: %c%c%c, upper['z']=%d\n", upper['a'], upper['b'], upper['c'], upper['z']);

	print("ints:");
	for(i = 0; i < sizeof ints / sizeof ints[0]; i++)
		print(" %d", ints[i]);
	print("\n");
	print("floats:");
	for(i = 0; i < sizeof floats / sizeof floats[0]; i++)
		print(" %g", floats[i]);
	print("\n");

	print("escapes: [tab\t] [quote\"] [apostrophe\'] [backslash\\]\n");
	print("sizeof \"abc\" = %d\n", sizeof "abc");

	r = $"añ€";
	print("rune string:");
	for(i = 0; r[i] != 0; i++)
		print(" %x", r[i]);
	print(" (%C%C%C), sizeof = %d\n", r[0], r[1], r[2], sizeof $"añ€");
}
