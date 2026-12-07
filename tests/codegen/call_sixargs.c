/*
 * Microbenchmark: all six SysV integer argregs (RDI RSI RDX RCX R8 R9).
 * Stresses docall()'s push-all-then-pop-into-argregs shuffle.
 */
extern int foo(int, int, int, int, int, int);

int
test(int a, int b, int c, int d, int e, int f)
{
	return foo(a, b, c, d, e, f);
}

int
main(void)
{
	return test(1, 2, 3, 4, 5, 6);
}
