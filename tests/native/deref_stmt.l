/* `*p;` as a bare statement (OIND's own dedicated gen_stmt() case,
 * found alongside discarded_expr_stmt.l's own more general fix - a
 * bare dereference has no side effect of its own, but the POINTER
 * expression being dereferenced might, and must still run even
 * though the loaded value itself is discarded).
 *
 * `*p;` where p points at a plain local - no side effect, must
 * compile and run without touching `calls`. `*f();` where f() has a
 * real side effect - f() must still run even though its returned
 * pointer's own pointee is never read.
 * Expected: calls == 1 (only f() increments it, once). */
extern void exit(int);

int calls;

int *
f(void)
{
	calls = calls + 1;
	return &calls;
}

void main(void)
{
	int *p, x;

	calls = 0;
	x = 5;
	p = &x;
	*p;
	*f();
	exit(calls);
}
