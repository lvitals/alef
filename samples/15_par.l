/*
 * `par { s1; s2; ... }` runs each statement of its body in parallel -
 * in effect forking a process per statement - and joins them all at
 * the closing brace: nothing after the block runs until every branch
 * has finished. The order the branches run in is undefined, but all of
 * them share the enclosing function's automatics and parameters, so
 * each branch below writes its own result variable and main reads
 * them once the join is over. A branch may be any statement,
 * including a braced block or a call; a function called from a branch
 * gets its own, private stack growth.
 */
#include <alef.h>

int
sum(int *a, int lo, int hi)
{
	int i, s;

	s = 0;
	for(i = lo; i < hi; i++)
		s += a[i];
	return s;
}

void
main(void)
{
	int a[100], i, lo, hi, total;
	byte *active, *passive;

	for(i = 0; i < 100; i++)
		a[i] = i+1;

	/* split one computation in two halves, joined before the print */
	par {
		lo = sum(a, 0, 50);
		hi = sum(a, 50, 100);
	}
	total = lo + hi;
	print("lo=%d hi=%d total=%d\n", lo, hi, total);

	/* double buffering (users_guide.md's read-ahead sketch): "display"
	 * one buffer while "decoding" the next into the other, then swap */
	active = "block 0";
	passive = nil;
	for(i = 1; i <= 3; i++) {
		par {
			print("display %s\n", active);
			{
				if(i < 3)
					passive = "block N";
				else
					passive = nil;
			}
		}
		(active, passive) = (passive, active);
		if(active == nil)
			break;
	}
	print("done\n");
}
