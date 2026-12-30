/* what the amd64 optimizer must get right: immediates at the edges of
 * their fields, folded addresses, values reused across stores, inlined
 * calls (docs/en/book/04a-middle-end.md) */
#include <setjmp.h>

struct S { int a; long b; short c[3]; };

static int gi[16];
static long gl[16];
static double gd[8];
static struct S gs[8];
static int calls;

static int seven(void) { calls++; return 7; }
static void swap(long *a, long *b) { long t = *a; *a = *b; *b = t; }
static int clamp(int v, int lo, int hi) { if(v < lo) return lo; if(v > hi) return hi; return v; }
static signed char narrow(signed char c) { return c + 1; }
static int count(int n) { int k = 0; while(n > 0) { n -= 2; k++; } return k; }
static int twice(int n) { return count(n) + count(n + 2); }
static double half(double d) { return d * 0.5; }
static void nothing(int x) { (void)x; }
static int fact(int n) { return n < 2 ? 1 : n * fact(n - 1); }

static long imm(long x) { return x + 0x7fffffffl + 0x80000000l - 0x80000001l; }
static long mask(long x) { return (x & 0xffffffffl) ^ 0xffffffff00000000l; }
static unsigned udiv(unsigned x) { return x / 8 + x % 8 + x / 0x80000000u + x % 0x80000000u; }
static int sdiv(int x) { return x / 8 * 100 + x % 8; }
static long mul(long x) { return x * 4294967296l + x * -3 + x * 1024; }
static int cmp8(signed char c, unsigned char u) { return (c == -1) + 2 * (u == 255) + 4 * (c < 0) + 8 * (u > 127); }

static int index(int *p, int i) { return p[i] + p[i + 1] * 10 + p[i - 1] * 100 + (&p[2])[i] * 1000; }

/* the loaded value is the one before the store */
static int stale(int *p, int i) { int o = p[i], k = i; i++; p[k] = 9; return o * 10 + p[k] + i; }

static int alias(int *p, int *q) { int a = *p + 1; *q = 50; return a + *p; }

static int volatiles(volatile int *p) { return *p + *p; }

static jmp_buf env;
static int jumps(void)
{
	volatile int n = 1;

	if(setjmp(env) == 0) {
		n = 2;
		longjmp(env, 1);
	}
	return n;
}

static int pressure(int a, int b, int c, int d, int e, int f, int g, int h)
{
	int i, t = 0;

	for(i = 0; i < 3; i++)
		t += (a * b + c * d) * (e * f - g * h) + (a + h) * (b + g) - ((c ^ f) + (d | e)) * i;
	return t;
}

int main(void)
{
	int i, m[3][4];
	long a = 1, b = 2;
	volatile int v = 21;

	for(i = 0; i < 16; i++) { gi[i] = i; gl[i] = i * 3; }
	for(i = 0; i < 8; i++) { gd[i] = i * 0.25; gs[i].a = i; gs[i].b = -i; gs[i].c[1] = i * 2; }
	for(i = 0; i < 12; i++) m[i / 4][i % 4] = i;

	if(seven() + seven() != 14 || calls != 2) return 1;
	swap(&a, &b); if(a != 2 || b != 1) return 2;
	swap(&gl[1], &gl[2]); if(gl[1] != 6 || gl[2] != 3) return 3;
	swap(&a, &a); if(a != 2) return 4;
	if(clamp(5, 0, 3) != 3 || clamp(-5, 0, 3) != 0 || clamp(2, 0, 3) != 2) return 5;
	if(narrow(127) != -128 || narrow((signed char)255) != 0) return 6;
	if(twice(5) != 7 || twice(0) != 1) return 7;
	if(half(3.0) != 1.5) return 8;
	nothing(seven()); if(calls != 3) return 9;
	if(fact(6) != 720) return 10;
	if(imm(1) != 0x7fffffffl || imm(-0x7fffffffl) != -1) return 11;
	if(mask(-1) != -1 || mask(1) != (long)0xffffffff00000001ul) return 12;
	if(udiv(0xffffffffu) != 0x1fffffffu + 7 + 1 + 0x7fffffffu) return 13;
	if(sdiv(-17) != -201 || sdiv(17) != 201) return 14;
	if(mul(3) != 3 * 4294967296l - 9 + 3072) return 15;
	if(cmp8(-1, 255) != 15 || cmp8(1, 1) != 0) return 16;
	if(index(gi, 5) != 5 + 60 + 400 + 7000) return 17;
	if(stale(gi, 4) != 40 + 9 + 5 || gi[4] != 9) return 18;
	if(alias(&gi[1], &gi[1]) != 52) return 19;
	if(volatiles(&v) != 42) return 20;
	if(jumps() != 2) return 21;
	if(pressure(1, 2, 3, 4, 5, 6, 7, 8) != 3 * (14 * -26 + 81) - 3 * (5 + 5)) return 22;
	for(i = 0; i < 8; i++)
		if(gs[i].b + gs[i].c[1] != gs[i].a || gd[i] * 4 != i) return 23;
	for(i = 1; i < 3; i++)
		if(m[i][i + 1] != i * 5 + 1 || *(*(m + i) + 2) != i * 4 + 2) return 24;
	return 0;
}
