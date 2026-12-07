/* __attribute__((regparm(N))): the first arguments in registers - one,
 * two, three and more arguments, bytes and words, a stepped pointer, a
 * parameter assigned, parameters live across calls, calls between
 * functions of the two conventions, a call whose arguments are calls,
 * recursion, a function with locals that keeps its frame, the attribute
 * given on the prototype only
 * expect: 0
 */
typedef unsigned char u8;
typedef unsigned short u16;
#define RP(n)	__attribute__((regparm(n)))

RP(1) static int len(const char *s);
RP(3) static u8 same(const u8 *a, const u8 *b, u8 n);
RP(3) static u8 add3(u8 a, u8 b, u8 c);
RP(3) static int four(int a, int b, int c, int d);
RP(2) static int sub2(int a, int b);
RP(3) static int fact(int n, int acc, int unused);
RP(2) static int across(int a, int b);
RP(3) static void fill(u8 *d, u8 v, u8 n);
RP(1) static int one(long big, int w);	/* the first is too wide: none in registers */
RP(3) static int frame(const u8 *p, int n, int k);

static int plain(int a, int b) { return a * 10 + b; }

/* the attribute on the prototype alone, the definition after its
 * caller: both sides take it from the prototype */
RP(2) int protoonly(int a, int b);
static int viaproto(void) { return protoonly(40, 2); }
int protoonly(int a, int b) { return a - b * 2; }

RP(1) static int
len(const char *s)
{
	int n = 0;

	while(*s++)
		n++;
	return n;
}

RP(3) static u8
same(const u8 *a, const u8 *b, u8 n)
{
	do {
		if(*a++ != *b++)
			return 0;
	} while(--n);
	return 1;
}

RP(3) static u8 add3(u8 a, u8 b, u8 c) { return a + b + c; }
RP(3) static int four(int a, int b, int c, int d) { return a - b + c - d; }
RP(2) static int sub2(int a, int b) { return a - b; }

RP(3) static int
fact(int n, int acc, int unused)
{
	(void)unused;
	if(n <= 1)
		return acc;
	return fact(n - 1, acc * n, 0);
}

RP(2) static int
across(int a, int b)
{
	int x = plain(a, b);		/* a and b live across the calls */
	int y = sub2(b, a);

	if(a > 5)
		a = 5;			/* a parameter assigned */
	return x + y + a + b;
}

RP(3) static void
fill(u8 *d, u8 v, u8 n)
{
	while(n--)
		*d++ = v;
}

RP(1) static int one(long big, int w) { return (int)(big >> 16) + w; }

RP(3) static int
frame(const u8 *p, int n, int k)
{
	u8 buf[8];
	int i, s = 0;

	for(i = 0; i < 8; i++)
		buf[i] = (u8)(p[i % n] + k);
	for(i = 0; i < 8; i++)
		s += buf[i];
	return s;
}

static int
caller(void)
{
	/* arguments that are calls, of both conventions */
	return sub2(plain(1, 2), four(sub2(9, 4), 1, 2, 3)) + plain(sub2(7, 2), add3(1, 1, 1));
}

int
main(void)
{
	static const u8 x[] = "abcdefghijk", y[] = "abcdefghijk", z[] = "abcdefghijX";
	static const u8 t[] = { 1, 2, 3 };
	u8 buf[6];

	if(len("") != 0 || len("msxdos") != 6)
		return 1;
	if(!same(x, y, 11) || same(x, z, 11) || !same(x, z, 10))
		return 2;
	if(add3(1, 2, 3) != 6 || add3(100, 100, 100) != (u8)300)
		return 3;
	if(four(10, 20, 30, 40) != -20 || sub2(3, 10) != -7)
		return 4;
	if(fact(7, 1, 99) != 5040)
		return 5;
	if(across(3, 4) != 34 + 1 + 3 + 4 || across(9, 2) != 92 - 7 + 5 + 2)
		return 6;
	buf[0] = buf[5] = 9;
	fill(buf + 1, 0x5A, 4);
	if(buf[0] != 9 || buf[1] != 0x5A || buf[4] != 0x5A || buf[5] != 9)
		return 7;
	if(one(0x00070000L, 5) != 12)
		return 8;
	if(frame(t, 3, 10) != (1 + 2 + 3 + 1 + 2 + 3 + 1 + 2) + 80)
		return 9;
	if(caller() != (12 - (5 - 1 + 2 - 3)) + (50 + 3))
		return 10;
	if(viaproto() != 36)
		return 11;
	return 0;
}
