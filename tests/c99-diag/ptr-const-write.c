/* char *const * is assignable; writing through *p is not (diag). */
int
main(void)
{
	char *const *p;
	char *q;

	*p = q;
	return 0;
}
