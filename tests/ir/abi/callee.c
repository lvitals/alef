#include "defs.h"
struct I2 i2(struct I2 a, struct I2 b) { struct I2 r; r.a = a.a + b.b; r.b = a.b * b.a; return r; }
struct F2 f2(struct F2 x, double k) { x.x *= k; x.y += k; return x; }
struct D1 d1(struct D1 x) { x.d = -x.d; return x; }
struct LD ld(struct LD x, struct DL y) { x.l += y.l; x.d += y.d; return x; }
struct D2 d2(struct D2 x, struct D2 y, struct D2 z, struct D2 w, struct D2 v) { struct D2 r; r.a = x.a+y.a+z.a+w.a+v.a; r.b = x.b*y.b*z.b*w.b*v.b; return r; }
struct L2 l2(struct L2 x, long a, long b, long c, long d, struct L2 y) { x.a += a * 10 + y.b; x.b += b + c + d + y.a; return x; }
struct L3 l3(struct L3 x, int a, int b, int c, int d, int e, struct L3 y) { x.a += y.c + a; x.b += b + c; x.c += d * e + y.a; return x; }
long many(long a, long b, long c, long d, long e, long f, long g, double h, struct LD x, long i) { return a+b+c+d+e+f+g+(long)h+x.l+(long)x.d+i; }
