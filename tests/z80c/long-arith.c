/* expect: 37 */
/* unsigned long wraps modulo 2^32; signed long divides toward zero. */
int
main(void)
{
	unsigned long a = 4000000000UL;
	long b = -100000L;
	unsigned long w = 0xffffffffUL;

	a *= 3;			/* 3410065408 */
	b /= 7;			/* -14285 */
	w += 2;			/* 1 */
	return (int)(a % 251) - 241 + (int)(((b % 256) + 256) % 256) - 51 +
		(int)w * 37;
}
