/* const/volatile/restrict are tracked; legal uses must compile. */
int
main(void)
{
	const int x = 1;
	int y = 0;
	const int *cp;
	int *restrict rp;
	volatile int v;

	y = x;
	cp = &y;
	rp = &y;
	v = 2;
	/* Reassigning a pointer-to-const is fine; the pointee is const. */
	cp = (const int *)0;
	(void)cp;
	(void)rp;
	return (y == 1 && v == 2) ? 0 : 1;
}
