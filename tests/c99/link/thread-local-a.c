/* A thread-local variable defined here and used from thread-local-b.c
 * (extern __thread); a same-named static one in each unit stays
 * private. alef-ld merges both units' .tdata into one PT_TLS image. */
__thread int shared = 41;
static __thread int priv = 3;

int
getpriv(void)
{
	return priv;
}
