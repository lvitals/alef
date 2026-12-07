/*
 * Polymorphic values made in one unit and taken apart by a typeof in
 * another. Each unit used to number its types from 0 in its own tables
 * (and define them globally, so they also clashed at link time); a
 * value now carries its type signature, the same in every unit.
 */
#include <alef.h>
typedef Poly;
aggr Point { int x; int y; };
void show(Poly);
void
main(void)
{
	Point p;

	p.x = 3;
	p.y = 4;
	show((alloc Poly)p);
	show((alloc Poly)42);
	show((alloc Poly)"str");
}
