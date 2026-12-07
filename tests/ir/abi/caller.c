/* By-value aggregate ABI (System V on amd64): callee.c and caller.c each built
 * through the IR or by the host C compiler (run_ir_tests), every run compared
 * with `expected` (from gcc). */
#include <stdio.h>
#include "defs.h"
int main(void)
{
	struct I2 p = { 3, 4 }, q = { 5, 6 }, r2;
	struct F2 f = { 1.5f, 2.5f }, rf;
	struct D1 d = { 3.25 }, rd1;
	struct LD x = { 10, 0.5 }, rl;
	struct DL y = { 0.25, 20 };
	struct D2 z = { 1, 2 }, rd;
	struct L2 m = { 1, 2 }, n = { 30, 40 }, rm;
	struct L3 l = { 1, 2, 3 }, k = { 100, 200, 300 }, r3;
	r2 = i2(p, q); rf = f2(f, 2.0); rd1 = d1(d); rl = ld(x, y); rd = d2(z, z, z, z, z);
	rm = l2(m, 1, 2, 3, 4, n); r3 = l3(l, 1, 2, 3, 4, 5, k);
	printf("%d %d %g %g %g %ld %g %g %g %ld %ld %ld %ld %ld %ld\n", r2.a, r2.b, rf.x, rf.y, rd1.d,
		rl.l, rl.d, rd.a, rd.b, rm.a, rm.b, r3.a, r3.b, r3.c, many(1, 2, 3, 4, 5, 6, 7, 8.5, x, 9));
	return 0;
}
