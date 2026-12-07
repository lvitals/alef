/* Assigning const T* to T* discards qualifiers. */
int
main(void)
{
	const int x = 1;
	const int *cp = &x;
	int *p;

	p = cp;
	return *p;
}
