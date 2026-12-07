/*
 * A tuple is a complex type whose members are all unnamed - meant to
 * be moved as a unit (returned from a function, sent on a channel,
 * assigned), not accessed member-by-member; there is no `.member`
 * syntax for an unnamed member, only whole-tuple assignment/
 * destructuring. The tuple *operator*, `(a, b, ...)`, builds an
 * unnamed tuple value inline - it's also how multiple values are
 * returned from, and destructured out of, a function in one
 * statement, and (via the same promotion rules aggr uses - see
 * samples/04_aggr.l) it can be assigned straight into an `aggr` of
 * matching member types, which is how most real Alef code prefers to
 * bundle a pair of values (named members read better than
 * destructuring every time).
 */
#include <alef.h>

typedef tuple(int, int) Pair;	/* a real tuple type: members stay unnamed */

aggr Rat {			/* the aggr equivalent, with named members */
	int	num;
	int	den;
};

Pair
swapped(int a, int b)
{
	return (b, a);		/* the tuple operator, matching Pair's shape */
}

Rat
ratmk(int n, int d)
{
	return (n, d);		/* tuple operator promoted into Rat's members */
}

void
main(void)
{
	Pair p;
	Rat r;
	int a, b;

	p = swapped(1, 2);
	(a, b) = p;		/* destructure a tuple into two variables */
	print("swapped: %d %d\n", a, b);

	r = ratmk(1, 2);
	print("rat: %d/%d\n", r.num, r.den);

	/* swap two ints with one tuple assignment, no temporary needed */
	(a, b) = (b, a);
	print("swapped again: %d %d\n", a, b);
}
