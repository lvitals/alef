/*
 * Grammar coverage (reference manual, section 8): a nested `{...}` inside a tuple constructor, and an aggr as a tuple element (tcomp).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
aggr In { int a; int b; };
aggr Out { int x; In in; float f; };
void
main(void)
{
	Out o;
	In i;

	o = (1, {2, 3}, 4.5);
	print("%d %d %d %g\n", o.x, o.in.a, o.in.b, o.f);
	i = (7, 8);
	o = (5, i, 0.25);		/* an aggregate element, copied */
	print("%d %d %d %g\n", o.x, o.in.a, o.in.b, o.f);
}
