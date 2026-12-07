/* All 6 real argument registers (RDI/RSI/RDX/RCX/R8/R9) - docall()'s
 * push-then-pop-in-reverse sequence, at the documented limit. */
extern void exit(int);

int
sum6(int a, int b, int c, int d, int e, int f)
{
	return a + b + c + d + e + f;
}

void
main(void)
{
	exit(sum6(1, 2, 3, 4, 5, 6));
}
