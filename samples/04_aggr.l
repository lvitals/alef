/*
 * `aggr` is Alef's struct - like C's `struct`+`typedef` combined, a
 * complex type must be declared before it's bound to a variable.
 * Unlike C, a member may be unnamed (just a type, no tag); its own
 * members are then promoted and can be referenced directly through
 * the outer aggregate, and assignment/argument-passing between a
 * complex type and the type of one of its unnamed members is
 * automatic (see Point/Circle below).
 */
#include <alef.h>

aggr Point {
	int	x;
	int	y;
};

aggr Circle {
	int	radius;
	Point;			/* unnamed member: promotes x, y */
};

aggr Line {
	Point	p1;		/* named: no ambiguity to resolve */
	Point	p2;
};

int
eqpt(Point a, Point b)
{
	return a.x == b.x && a.y == b.y;
}

void
main(void)
{
	Circle c;
	Line ln;
	Point p;

	c.radius = 5;
	c.x = 1;		/* promoted from the unnamed Point member */
	c.y = 2;

	ln.p1.x = 0;
	ln.p1.y = 0;
	ln.p2.x = 3;
	ln.p2.y = 4;

	p = c;			/* Circle's unnamed Point member promotes here */
	print("p = (%d,%d)\n", p.x, p.y);
	print("eqpt(c, p) = %d\n", eqpt(c, p));
	print("line length^2 = %d\n",
		(ln.p2.x-ln.p1.x)*(ln.p2.x-ln.p1.x) +
		(ln.p2.y-ln.p1.y)*(ln.p2.y-ln.p1.y));
}
