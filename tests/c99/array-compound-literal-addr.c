/* `&(T[N]){...}` and `(T[N]){...}` with a constant-expression size, as musl's
 * abort() passes to rt_sigprocmask: &(long[_NSIG/(8*sizeof(long))]){1UL<<(n-1)}. */
static long second(void *p) { return ((long *)p)[1]; }
static long sum(long *p) { return p[0] + p[1]; }

int
main(void)
{
	if (second(&(long[2]){5, 7}) != 7)
		return 1;
	if (sum((long[2]){5, 7}) != 12)
		return 2;
	if (second(&(long[65/(8*sizeof(long))+1]){1UL<<3, 9}) != 9)
		return 3;
	return 0;
}
