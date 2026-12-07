/* signed 16- and 8-bit compares, each predicate: variable against
 * variable (the difference overflowing too), against a constant, against
 * zero
 * expect: 0
 */
typedef signed char i8;

static volatile int vals[] = { -32768, -32767, -300, -1, 0, 1, 300, 32766, 32767 };
static volatile i8 bytes[] = { -128, -1, 0, 1, 127 };

static int
bits(int a, int b)
{
	return (a < b) | (a <= b) << 1 | (a > b) << 2 | (a >= b) << 3;
}

static int
expect(long a, long b)
{
	return (a < b) | (a <= b) << 1 | (a > b) << 2 | (a >= b) << 3;
}

int
main(void)
{
	int i, j, n = sizeof vals / sizeof vals[0];

	for(i = 0; i < n; i++)
		for(j = 0; j < n; j++)
			if(bits(vals[i], vals[j]) != expect(vals[i], vals[j]))
				return 1 + i;
	for(i = 0; i < n; i++) {
		int a = vals[i];

		if(((a < 0) != (vals[i] < 0L)) || ((a >= 0) != (vals[i] >= 0L)))
			return 20;
		if(((a < 300) != ((long)vals[i] < 300L)) || ((a > -300) != ((long)vals[i] > -300L)) ||
		   ((a <= -32768) != ((long)vals[i] <= -32768L)) || ((a >= 32767) != ((long)vals[i] >= 32767L)))
			return 21;
	}
	for(i = 0; i < 5; i++)
		for(j = 0; j < 5; j++) {
			i8 a = bytes[i], b = bytes[j];

			if(((a < b) != (i < j)) || ((a > b) != (i > j)) || ((a <= b) != (i <= j)))
				return 30;
		}
	for(i = 0; i < 5; i++) {
		i8 a = bytes[i];
		int v = bytes[i];

		if((a < 5) != (v < 5) || (a > -3) != (v > -3) || (a <= 127) != (v <= 127) ||
		   (a >= -128) != (v >= -128) || (a < -128) != 0 || (a > 126) != (v > 126) ||
		   (a == -1) != (v == -1) || (a != 1) != (v != 1) || (a < 0) != (v < 0))
			return 31;
	}
	return 0;
}
