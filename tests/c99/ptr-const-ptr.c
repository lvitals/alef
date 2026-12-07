/* Outer pointer of char *const * is assignable. */
int
main(void)
{
	char *a;
	char *const *p;
	char *const *q;

	a = 0;
	p = &a;
	q = p;
	(void)q;
	return 0;
}
