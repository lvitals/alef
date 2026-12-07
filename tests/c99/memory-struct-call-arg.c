/* a MEMORY-class (>16 byte) struct returned by a call, passed directly as an argument */
typedef struct { long a, b, c; } Big;
typedef struct { long double x; int i; } LDI;
static Big mk(long a, long b, long c){ Big r = { a, b, c }; return r; }
static long sum(int k, Big v, int m){ return k + v.a * 10 + v.b * 100 + v.c * 1000 + m * 10000; }
static LDI mki(long double v, int i){ LDI r = { v, i }; return r; }
static long double geti(LDI a){ return a.x + a.i; }
int main(void)
{
	if(sum(1, mk(2, 3, 4), 5) != 54321) return 1;
	if(sum(1, mk(2, 3, 4), sum(0, mk(1, 0, 0), 0)) != 104321) return 2;
	if(geti(mki(2.5L, 4)) != 6.5L) return 3;
	return 0;
}
