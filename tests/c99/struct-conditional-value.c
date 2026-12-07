/* A struct-valued `c ? a : b` used as a function argument, a return
 * value and an initializer: the native backend used to stop with
 * "address-of requires a simple variable" (type.c OCOND now gives the
 * result a temporary). */
struct P { long a, b; };

static struct P
neg(struct P p)
{
	p.a = -p.a;
	p.b = -p.b;
	return p;
}

static long
take(struct P p)
{
	return p.a * 10 + p.b;
}

static struct P
pick(int c, struct P x, struct P y)
{
	return c ? x : neg(y);
}

int
main(int argc, char **argv)
{
	struct P x = { 5, 6 }, y = { 1, 2 };
	struct P z = argc > 5 ? y : neg(x);
	int ok;

	(void)argv;
	ok = take(argc > 5 ? neg(x) : x) == 56 &&
		take(argc < 5 ? neg(x) : x) == -56 &&
		take(pick(1, x, y)) == 56 && take(pick(0, x, y)) == -12 &&
		z.a == -5 && z.b == -6;
	return !ok;
}
