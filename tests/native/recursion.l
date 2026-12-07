/* Real recursion: fact() calls itself, each call getting its own
 * independent stack frame (push rbp/sub rsp per invocation, exactly
 * like any other call - nothing recursion-specific was needed). The
 * recursive call's result goes through a temp (`r`) before being used
 * in arithmetic - a call nested directly inside a larger expression
 * (`n * fact(n-1)`) is a separate, still-unsupported case (gen_expr()'s
 * own OCALL fatal()) documented in native.c's docall() header. */
extern void exit(int);

int
fact(int n)
{
	int r;

	if(n <= 1)
		return 1;
	r = fact(n - 1);
	return n * r;
}

void
main(void)
{
	exit(fact(5));
}
