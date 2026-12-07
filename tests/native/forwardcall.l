/* A call to a function defined AFTER the caller in the source - the
 * label funclabel() hands out for `helper` is allocated at the call
 * site (forward reference), and only resolved to a real offset once
 * `helper`'s own six_func() runs later - the same two-pass mechanism
 * an `if`/`while` forward jump already relies on. */
extern void exit(int);

int helper(int);

void
main(void)
{
	exit(helper(10));
}

int
helper(int x)
{
	return x + 1;
}
