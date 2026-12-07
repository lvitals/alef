/* By-value aggregate ABI (System V on amd64): callee.c and caller.c each built
 * through the IR or by the host C compiler (run_ir_tests), every run compared
 * with `expected` (from gcc). */
#include <stdio.h>
#include "defs.h"
int main(void)
{
	struct C1 a = { 7 }; struct S3 b = { 1, 2, 3 }; struct I2 p = { 3, 4 }, q = { 5, 6 };
	struct F2 f = { 1.5f, 2.5f }; struct D1 d = { 3.25 }; struct LD x = { 10, 0.5 }; struct DL y = { 0.25, 20 };
	struct D2 z = { 1, 2 }; struct L3 l = { 1, 2, 3 }, l2 = { 100, 200, 300 }; struct M mm = { 1, 2, 0.5f, 4 };
	struct C12 c; union U uu; int k;
	struct I2 r2; struct F2 rf; struct LD rl; struct D2 rd; struct L3 r3; struct M rm; struct C12 rc;
	struct C1 ra; struct S3 rs; struct D1 rd1; union U ru;
	for(k = 0; k < 12; k++) c.b[k] = k;
	uu.l = 41;
	r2 = i2(p, q); rf = f2(f, 2.0); rl = ld(x, y); rd = d2(z, z, z, z, z); r3 = l3(l, 1, 2, 3, 4, 5, l2);
	rm = m(mm, p, q, p, q, p, q); rc = c12(c);
	ra = c1(a); rs = s3(b, 1); rd1 = d1(d); ru = u(uu);
	printf("%d %d%d%d %d %d %g %g %g %ld %g %g %g %ld %ld %ld %d %d %g %d %d %d %ld %ld\n",
		ra.a, rs.a, rs.b, rs.c, r2.a, r2.b, rf.x, rf.y, rd1.d, rl.l, rl.d,
		rd.a, rd.b, r3.a, r3.b, r3.c, rm.c, rm.s, rm.f, rm.i, rc.b[0] + rc.b[11], rc.b[5],
		ru.l, many(1, 2, 3, 4, 5, 6, 7, 8.5, x, 9));
	{
		struct A16 al = { 3, 4 };
		printf("%ld\n", a16(1, 2, 3, 4, 5, 6, 7, al, 9));
	}
	{
		struct W w = { 'a', 1.25L };
		long double t = 1.0L / 3.0L;

		w = ldbump(w);
		printf("%.21Lg %.21Lg %c %.21Lg %.21Lg %g\n", ldmix(3, 0.5L, 2.0, 4.0L, 18000000000000000000UL, 0.5f),
			ldsum(3, 1.5L, 2.25L, t), w.c, w.x, (long double)(unsigned long)1e19L, negz(0.0));
	}
	{
		union U vu; struct LD vl = { 1, 2.5 }; struct VD vd = { 0.5, 0.25 };
		struct VM vm = { 3, 1.5f, 2.25 }; struct VB vb = { 4, 5, 6 };

		vu.l = 9;
		printf("%.17g\n", vawalk(3, vu, vl, vd, vm, vb, vu, vl, vd, vm, vb, vu, vl, vd, vm, vb));
	}
	return 0;
}
