/* A struct larger than 16 bytes is MEMORY class: passed by value on the
 * caller's stack, mixed with register arguments, and copyable by value. */
typedef struct F F;
struct F {
	long a;
	long b;
	long c;
	long d;
};

typedef struct C C;
struct C {
	long x;
	F f;
};

static long
sum(int p, F f, int q, F g)
{
	return p + f.a + f.b*10 + f.c*100 + f.d*1000 + q*10000 + g.d*100000;
}

static long
asn(C *c, F f)
{
	c->f = f;
	return c->f.d;
}

int
main(void)
{
	F f, g;
	C c;
	long r, d;

	f.a = 1; f.b = 2; f.c = 3; f.d = 4;
	g.a = 0; g.b = 0; g.c = 0; g.d = 5;
	r = sum(7, f, 9, g);
	d = asn(&c, f);
	if(r != 7+1+20+300+4000+90000+500000)
		return 1;
	if(d != 4 || c.f.b != 2)
		return 2;
	return 0;
}
