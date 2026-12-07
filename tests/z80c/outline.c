/* code repeated across functions, shared as routines (the default for
 * size): frame values, structure members, 32-bit runtime calls and
 * values kept on the stack, each copy still computing its own
 * expect: 0
 */
typedef unsigned char u8;

struct S { u8 a, b; int c; long d; };

static struct S s1 = { 1, 2, 300, 70000L }, s2 = { 3, 4, -5, -80000L };

static int f1(struct S *p, int k) { p->c += k * p->a - p->b; p->d += p->c; return p->c + p->a * 3; }
static int f2(struct S *p, int k) { p->c += k * p->a - p->b; p->d += p->c; return p->c + p->a * 3; }
static int f3(struct S *p, int k) { p->c += k * p->a - p->b; p->d -= p->c; return p->c - p->a * 3; }
static int g(int x, int y, int z) { return (x * 7 + y) * (z - x) + (x * 7 + y); }

int
main(void)
{
	int r1 = f1(&s1, 10), r2 = f2(&s2, 10), r3 = f3(&s1, -2);

	if(r1 != 308 + 3 || r2 != 21 + 9 || r3 != 304 - 3)
		return 1;
	if(s1.c != 304 || s1.d != 70000L + 308 - 304 || s2.c != 21 || s2.d != -80000L + 21)
		return 2;
	if(g(1, 2, 3) != 9 * 2 + 9 || g(3, -1, 0) != 20 * -3 + 20)
		return 3;
	return 0;
}
