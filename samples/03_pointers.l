/*
 * Pointers work like C's: `&` takes an address, `*` (prefix)
 * dereferences, `*` (in a declaration) declares a pointer type.
 * Alef additionally uses `alloc`/`unalloc` - not malloc/free - to
 * allocate and release storage for a pointer (or, as in
 * samples/07_proc_chan.l, a channel).
 */
#include <alef.h>

void
swap(int *a, int *b)
{
	int t;

	t = *a;
	*a = *b;
	*b = t;
}

void
main(void)
{
	int x, y;
	int *p;

	x = 1;
	y = 2;
	swap(&x, &y);
	print("x=%d y=%d\n", x, y);

	/* alloc gives p fresh, zeroed storage for one int; unalloc frees it */
	alloc p;
	*p = 10;
	print("*p=%d\n", *p);
	unalloc p;
}
