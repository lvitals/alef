/* values read once, later in their block, kept on the stack: across
 * calls, nested, read by a compare, a switch, a store, a return and as
 * a call's last argument
 * expect: 0
 */
typedef unsigned char u8;

static int calls;

static int g(int v) { calls++; return v * 2; }
static int h(int a, int b, int c) { return a * 100 + b * 10 + c; }
static u8 bump(u8 v) { calls++; return v + 1; }

static int
nest(int a, int b, int c, int d)
{
	return (a * b) + (c * d) * (a - g(d));
}

static int
pick(int a, int b)
{
	int k = a * 7;

	g(b);
	switch(k) {
	case 21: return 1;
	case 28: return 2;
	}
	return 3;
}

static int
lastarg(int a, int b)
{
	return h(g(a), b + 1, a * b);
}

static void
put(u8 *p, u8 v, u8 w)
{
	u8 x = v * 3;

	p[bump(w)] = x;
}

static int
cmp(int a, int b)
{
	int x = a * 5;

	return x < g(b) ? -1 : 1;
}

int
main(void)
{
	u8 buf[8] = { 0 };

	if(nest(2, 3, 4, 5) != 6 + 20 * (2 - 10))
		return 1;
	if(pick(3, 1) != 1 || pick(4, 1) != 2 || pick(5, 1) != 3)
		return 2;
	if(lastarg(3, 4) != 6 * 100 + 5 * 10 + 12)
		return 3;
	put(buf, 7, 2);
	if(buf[3] != 21)
		return 4;
	if(cmp(1, 3) != -1 || cmp(9, 3) != 1)
		return 5;
	if(calls != 1 + 3 + 1 + 1 + 2)
		return 6;
	return 0;
}
