/* A MEMORY-class struct return (hidden pointer in RDI) combined with
 * arguments passed on the stack: long double (x87 = MEMORY) and integer
 * overflow past the six argument registers. musl's fmal.c relies on this. */
struct dd {
	long double hi, lo;
};

struct big {
	long a, b, c;
};

static struct dd
dd_add(long double a, long double b)
{
	struct dd r;

	r.hi = a + b;
	r.lo = a - b;
	return r;
}

static struct big
mk(long a, long b, long c, long d, long e, long f, long g, long h)
{
	struct big r;

	(void)b; (void)c; (void)d; (void)e;
	r.a = a + h;
	r.b = g;
	r.c = f;
	return r;
}

int
main(void)
{
	struct dd s;
	struct big t;

	s = dd_add(5.0L, 2.0L);
	if (s.hi != 7.0L || s.lo != 3.0L)
		return 1;
	t = mk(1, 2, 3, 4, 5, 6, 7, 8);
	if (t.a != 9 || t.b != 7 || t.c != 6)
		return 2;
	return 0;
}
