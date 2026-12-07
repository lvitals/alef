/* See agglist_b.l - this file (linked FIRST, per run-link-tests.sh's
 * own alphabetical `_a` before `_b` ordering) deliberately has no data
 * segment of its own, so agglist_b.l's own real data (its `names[]`
 * array of string-literal addresses) lands at a NON-ZERO offset within
 * 6l's merged data segment - the exact condition that used to make
 * native.c bake a wrong address for a same-file aggregate-list
 * string-address element (see agglist_b.l's own note). Expected
 * (agglist.exit): lookup(1)[0] = 'o' = 111. */
extern char *lookup(int);
extern void _exit(int);	/* no libc here: alef-cc lowers _exit to exit_group(2) */

void main(void)
{
	char *p;

	p = lookup(1);
	_exit(p[0]);
}
