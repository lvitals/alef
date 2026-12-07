/* expect: 0 */
/* binary64 arithmetic whose results are exact: products whose
 * significands multiply past 2 (normalized one place further), sums
 * with a carry out of the significand, quotients, comparisons and the
 * conversions. Returns how many are wrong. */
static int bad;

static void
eq(double got, double want)
{
	if(got != want)
		bad++;
}

int
main(void)
{
	volatile double three = 3.0, hundred = 100.0, half = 0.5, seven = 7.0;
	volatile double big = 1048576.0, neg = -2.5;
	volatile int i = -7;

	eq(three * three, 9.0);
	eq(three * hundred, 300.0);
	eq(hundred * three, 300.0);
	eq(1.5 * three, 4.5);
	eq(seven * seven, 49.0);
	eq(0.75 * 12.0 * half, 4.5);
	eq(neg * three, -7.5);
	eq(neg * neg, 6.25);
	eq(big * big, 1099511627776.0);
	eq(three + seven, 10.0);
	eq(0.75 + 0.75, 1.5);
	eq(hundred - 0.25, 99.75);
	eq(half - three, -2.5);
	eq(big + 1.0, 1048577.0);
	eq(hundred / 4.0, 25.0);
	eq(300.0 / three, 100.0);
	eq(neg / half, -5.0);
	eq(1.0 / 8.0, 0.125);
	if(!(three < hundred) || !(neg < half) || three == hundred || !(seven >= seven))
		bad++;
	if((int)(three * hundred) != 300 || (int)neg != -2 || (int)(seven / 2.0) != 3)
		bad++;
	eq((double)i, -7.0);
	eq((double)(i * i), 49.0);
	return bad;
}
