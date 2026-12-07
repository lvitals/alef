/*
 * Microbenchmark: values live across a call.
 * x is used at the call; y is live across foo(x) and used after.
 * Ideal: y in a callee-saved register (or one spill), not full shuffle.
 *
 *   build/alefc-bootstrap -6 -o /tmp/temps_live tests/codegen/temps_live_call.c
 *   (link needs foo — see all-in-one below or provide a stub)
 */
extern int foo(int);

int
f(int a)
{
	int x = a + 1;
	int y = a + 2;
	int z = foo(x);
	return z + y;
}

int
foo(int a)
{
	return a * 2;
}

int
main(void)
{
	return f(40);
}
