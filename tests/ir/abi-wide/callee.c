#include <stdarg.h>
#include "defs.h"
struct C1 c1(struct C1 x) { x.a += 1; return x; }
struct S3 s3(struct S3 x, int k) { x.a += k; x.c -= k; return x; }
struct I2 i2(struct I2 a, struct I2 b) { struct I2 r; r.a = a.a + b.b; r.b = a.b * b.a; return r; }
struct F2 f2(struct F2 x, double k) { x.x *= k; x.y += k; return x; }
struct D1 d1(struct D1 x) { x.d = -x.d; return x; }
struct LD ld(struct LD x, struct DL y) { x.l += y.l; x.d += y.d; return x; }
struct D2 d2(struct D2 x, struct D2 y, struct D2 z, struct D2 w, struct D2 v) { struct D2 r; r.a = x.a+y.a+z.a+w.a+v.a; r.b = x.b*y.b*z.b*w.b*v.b; return r; }
struct L3 l3(struct L3 x, int a, int b, int c, int d, int e, struct L3 y) { x.a += y.c + a; x.b += b + c; x.c += d * e + y.a; return x; }
struct M m(struct M x, struct I2 a, struct I2 b, struct I2 c, struct I2 d, struct I2 e, struct I2 f) { x.c += a.a; x.s += b.b; x.f += c.a + d.b; x.i += e.a * f.b; return x; }
struct C12 c12(struct C12 x) { int k; for(k = 0; k < 12; k++) x.b[k] = x.b[k] * 2 + k; return x; }
union U u(union U x) { x.l ^= 1; return x; }
long many(long a, long b, long c, long d, long e, long f, long g, double h, struct LD x, long i) { return a+b+c+d+e+f+g+(long)h+x.l+(long)x.d+i; }
long a16(long r1, long r2, long r3, long r4, long r5, long r6, long odd, struct A16 s, long after) { return r1+r2+r3+r4+r5+r6 + odd*100 + s.a*1000 + s.b*10000 + after*100000; }
long double ldmix(int a, long double x, double d, long double y, unsigned long u, float f) { return a + x * y - d / 4 + u + f; }
long double ldsum(int n, ...) { va_list ap; long double s = 0; int i; va_start(ap, n); for(i = 0; i < n; i++) s += va_arg(ap, long double); va_end(ap); return s; }
struct W ldbump(struct W w) { w.x *= 2; w.c++; return w; }
double negz(double x) { return -x; }
double vawalk(int n, ...)
{
	va_list ap; double s = 0; int k;
	va_start(ap, n);
	for(k = 0; k < n; k++) {
		union U u = va_arg(ap, union U);
		struct LD l = va_arg(ap, struct LD);
		struct VD d = va_arg(ap, struct VD);
		struct VM m = va_arg(ap, struct VM);
		struct VB b = va_arg(ap, struct VB);
		s += u.l + l.l * 10 + l.d * 100 + d.x + d.y * 2 + m.i + m.f + m.d + b.a + b.b * 3 + b.c * 7;
	}
	va_end(ap);
	return s;
}
