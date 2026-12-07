/*
 * Grammar coverage (reference manual, section 8): the `private` storage class: one copy per proc (sclass: PRIVATE).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
private int mine;		/* one per proc */

void
worker(chan(int) c, int v)
{
	private int local;

	local = v;
	mine = v*10;
	c <-= mine + local;
}

void
main(void)
{
	chan(int) c;
	int a, b;

	alloc c;
	mine = 1;
	proc worker(c, 2);
	proc worker(c, 3);
	a = <-c;
	b = <-c;
	print("%d %d\n", a+b, mine);	/* main's copy is untouched */
}
