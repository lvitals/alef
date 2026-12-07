/* Compound assignment on a long double used as a VALUE (musl's floatscan.c
 * does `y /= ...` inside larger expressions). */
int
main(void)
{
	long double x = 100.0L, y;

	y = (x /= 4.0L);
	if (y != 25.0L || x != 25.0L)
		return 1;
	y = (x *= 2.0L);
	if (y != 50.0L)
		return 2;
	y = (x -= 10.0L);
	if (y != 40.0L)
		return 3;
	y = (x += 1.0L);
	return y == 41.0L ? 0 : 4;
}
