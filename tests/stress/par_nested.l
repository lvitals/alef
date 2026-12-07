/*
 * Stress: `par` with many branches, nested `par`, and `par` run from
 * many procs at once (par.c's fork/join), each branch writing only its
 * own slot, so the joins alone must order everything.
 */
#include <alef.h>

enum { NPROC = 4, ROUNDS = 200 };

int
leaf(int x)
{
	return x*x;
}

int
tree(int base)
{
	int a[8], s, i;

	par {
		a[0] = leaf(base+0);
		a[1] = leaf(base+1);
		a[2] = leaf(base+2);
		a[3] = leaf(base+3);
		par {
			a[4] = leaf(base+4);
			a[5] = leaf(base+5);
		}
		par {
			a[6] = leaf(base+6);
			a[7] = leaf(base+7);
		}
	}
	s = 0;
	for(i = 0; i < 8; i++)
		s += a[i];
	return s;
}

void
worker(chan(lint) res)
{
	int r;
	lint sum;

	sum = 0;
	for(r = 0; r < ROUNDS; r++)
		sum += tree(r);
	res <-= sum;
}

void
main(void)
{
	chan(lint) res;
	int i, r, k;
	lint tot, want;

	alloc res;
	for(i = 0; i < NPROC; i++)
		proc worker(res);
	tot = 0;
	for(i = 0; i < NPROC; i++)
		tot += <-res;
	want = 0;
	for(r = 0; r < ROUNDS; r++)
		for(k = 0; k < 8; k++)
			want += (lint)(r+k)*(r+k);
	print("sum ok %d\n", tot == NPROC*want);
}
