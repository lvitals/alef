/*
 * A guarded block calling into another unit that has a guarded block
 * of its own. Each unit numbers its sites from 0; they used to map onto
 * one shared runtime table, so both were the same (non-recursive) lock
 * and this deadlocked. Now each site is its unit's own static object.
 */
#include <alef.h>

int	inner(int);

void
main(void)
{
	int r;

	!{
		r = inner(20);
	}
	print("%d\n", r);
}
