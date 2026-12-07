/* arguments computed in the order they are pushed, each pushed where it
 * is computed: nested calls, bytes extended by sign, a struct result,
 * a call through a pointer, a value live across the calls
 * expect: 0
 */
typedef unsigned char u8;
typedef signed char i8;

struct P { int x, y; };

static int n;

static int f3(int a, int b, int c) { return a * 100 + b * 10 + c; }
static int g(int v) { n++; return v + 1; }
static int ext(int a, int b) { return a * 1000 + b; }
static struct P mk(int x, int y) { struct P p; p.x = x; p.y = y; return p; }
static int (*fp)(int, int, int) = f3;

static int
sum(u8 *v, int k)
{
	int s = 0, i, live = k * 3;

	for(i = 0; i < k; i++)
		s += f3(v[i], g(i), v[i] + i) + live;
	return s;
}

int
main(void)
{
	u8 v[3] = { 1, 2, 3 };
	i8 m = -2;
	u8 big = 250;
	struct P p;

	if(f3(g(1), 3 + 4, 2 * 4) != 2 * 100 + 7 * 10 + 8)
		return 1;
	if(ext(m, big) != -2 * 1000 + 250)
		return 2;
	if(sum(v, 3) != (100 + 10 + 1 + 9) + (200 + 20 + 3 + 9) + (300 + 30 + 5 + 9))
		return 3;
	p = mk(g(4), m * 3);
	if(p.x != 5 || p.y != -6)
		return 4;
	if(fp(m, big - 248, g(0)) != -200 + 20 + 1)
		return 5;
	if(n != 1 + 3 + 1 + 1)
		return 6;
	return 0;
}
