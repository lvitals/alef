/*
 * Microbenchmark: value live across a call.
 * `x` stays live through foo(x); forces callee-saved vs spill decision.
 * Ideal: keep x in rbx (or similar) across the call, or spill once.
 */
extern int foo(int);

int
test(int a)
{
	int x = a + 1;
	int y = foo(x);
	return y + x;
}

int
main(void)
{
	return test(40);
}
