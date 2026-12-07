/* The real register spill/restore mechanism (native.c's own
 * spillbelow()/restorebelow()) - every one of the five operations
 * that need the WHOLE scratch[] array to themselves (a nested call,
 * a comparison used as a value, the ternary, division/modulo, and
 * postfix ++/-- used as a value) used to fatal() when nested inside
 * a larger expression; now an enclosing value gets pushed onto the
 * real stack first and popped back after, same discipline as any
 * real function call's own callee-saved registers. Exercises all
 * five AND real depth-2 nesting (x + (y + add(...))) in one program.
 * Expected: 13 (x+add) + 2 (1+cmp) + 11 (1+ternary) + 4 (1+div) + 6
 * (1+postinc) + 113 (depth-2) = 149. */
extern void exit(int);

int add(int a, int b)
{
	return a + b;
}

void main(void)
{
	int x, y, g, total;

	x = 10;
	total = x + add(1, 2);			/* 13 - call nested */

	x = 5;
	y = 3;
	total = total + (1 + (x > y));		/* +2 = 15 - comparison nested */

	x = 4;
	total = total + (1 + (x > 0 ? 10 : 20)); /* +11 = 26 - ternary nested */

	x = 20;
	y = 6;
	total = total + (1 + (x / y));		/* +4 = 30 - division nested */

	g = 5;
	total = total + (1 + g++);		/* +6 = 36 - postinc nested */

	x = 100;
	y = 10;
	total = total + (x + (y + add(1, 2))); /* +113 = 149 - depth 2 */

	exit(total);
}
