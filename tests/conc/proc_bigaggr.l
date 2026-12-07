#include <alef.h>
/*
 * proc with a 16-byte INTEGER-class aggregate argument.
 */
aggr Big { int a; int b; int c; int d; };
chan(int) c;

void
worker(Big p)
{
	c <-= p.a + p.b + p.c + p.d;
}

void
main(void)
{
	Big p;
	int v;

	alloc c;
	p.a = 1; p.b = 2; p.c = 3; p.d = 4;
	proc worker(p);
	v = <-c;
	print("%d\n", v);
	terminate(nil);
}
