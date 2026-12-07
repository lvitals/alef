/*
 * a call through it is a direct call, not a load of a local object.
 */
static int seen;

void
reg(int a, int b)
{
	seen = a * 10 + b;
}

static int
f(int x)
{
	void reg(int, int);
	int y = 3;

	reg(x, y);
	return seen;
}

int
main(void)
{
	return f(4) == 43 ? 0 : 1;
}
