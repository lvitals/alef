/* Bare-metal test program (tests/run-bare-tests.sh): no <alef.h>, no libc,
 * no runtime.  The only OS-specific piece is bare_exit(), supplied per
 * architecture in exit_<arch>.s.  Expected exit status: 42. */
extern void bare_exit(int);
int total;
int
sum(int n)
{
	int i, s;
	s = 0;
	for(i = 1; i <= n; i++)
		s = s + i;
	return s;
}
void
main(void)
{
	total = sum(9);		/* 45 */
	bare_exit(total - 3);	/* 42 */
}
