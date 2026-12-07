/* Nested arithmetic (parenthesized sub-expressions on both sides of
 * the multiply) - exercises gen_expr()'s scratch-register depth
 * tracking beyond a single level. */
extern void exit(int);

void
main(void)
{
	int a;
	int b;
	int c;

	a = 1;
	b = 2;
	c = (a + b) * (a + b);
	exit(c);
}
