#include <alef.h>
/*
 * proc/task with an aggregate argument by value (≤8 bytes).
 */
aggr Pt { int x; int y; };
chan(int) c;

void
worker(Pt p)
{
	c <-= p.x + p.y;
}

void
main(void)
{
	Pt p;
	int v;

	alloc c;
	p.x = 3;
	p.y = 4;
	proc worker(p);
	v = <-c;
	print("%d\n", v);
	terminate(nil);
}
