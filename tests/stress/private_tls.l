/*
 * Stress: `private` (one copy per proc) hammered by many procs at
 * once - each proc counts in its own copy, so no count may leak into
 * another's.
 */
#include <alef.h>

enum { NPROC = 16, PER = 5000 };

private int mine;

void
worker(int id, chan(int) res)
{
	int i;

	mine = 0;
	for(i = 0; i < PER + id; i++)
		mine++;
	res <-= mine - id;	/* PER, unless another proc touched it */
}

void
main(void)
{
	chan(int) res;
	int i, bad;

	alloc res;
	mine = -1;
	for(i = 0; i < NPROC; i++)
		proc worker(i, res);
	bad = 0;
	for(i = 0; i < NPROC; i++)
		if(<-res != PER)
			bad++;
	print("leaks %d main %d\n", bad, mine);
}
