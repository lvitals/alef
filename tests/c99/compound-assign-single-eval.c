/* The l-value of a compound assignment / assignment used as a value is
 * evaluated exactly once (a[f()] op= y, including long double). */
static int idx;
static int side(void) { return idx++; }
static int fail;
#define CHECK(c) do { if(!(c)) fail = 1; } while(0)

int main(void)
{
	long double arr[4] = {1.0L, 2.0L, 3.0L, 4.0L};
	long double r;
	double d[3] = {1, 2, 3};
	long l[3] = {1, 2, 3};

	idx = 0;
	r = (arr[side()] += 10.0L);
	CHECK(idx == 1 && r == 11.0L && arr[0] == 11.0L && arr[1] == 2.0L);
	arr[side()] *= 2.0L;
	CHECK(idx == 2 && arr[1] == 4.0L && arr[2] == 3.0L);
	arr[side()] -= 1.0L;
	CHECK(idx == 3 && arr[2] == 2.0L);
	r = (arr[side()] = 7.5L);
	CHECK(idx == 4 && r == 7.5L && arr[3] == 7.5L);
	arr[0] = 8.0L;
	arr[1] = 2.0L;
	idx = 0;
	arr[side()] /= arr[1];
	CHECK(idx == 1 && arr[0] == 4.0L);

	idx = 0;
	d[side()] += 5;
	CHECK(idx == 1 && d[0] == 6 && d[1] == 2);
	l[side()] <<= 2;
	CHECK(idx == 2 && l[1] == 8 && l[0] == 1);
	l[side()] %= 2;
	CHECK(idx == 3 && l[2] == 1);
	return fail;
}
