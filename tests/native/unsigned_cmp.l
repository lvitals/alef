/* Real unsigned comparison, both as a value (r = a >= b;) and the
 * genuine signed/unsigned divergence that proves it: 0-1 as uint
 * wraps to 0xffffffff, which is unsigned >= 1 (a real, large number)
 * even though the same bit pattern is < 1 signed. Exercises
 * type.c's OGEQ->OHIS rewrite for unsigned operands, native.c's own
 * AJLO/AJHI/AJLOS/AJHIS (six.h) in jumptrue(), and gen_expr()'s own
 * comparison-as-value case (jumptrue() reused to pick between two
 * immediate loads, not just to branch) - all three new this session.
 * Expected: 1. */
extern void exit(int);

void main(void)
{
	uint a;
	uint b;
	int r;

	a = 0 - 1;
	b = 1;
	r = a >= b;
	exit(r);
}
