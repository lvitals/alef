/* 32- and 64-bit arguments from constants and from widened 8- and
 * 16-bit values, signed and not, with other values computed between
 * the widening and the call
 * expect: 0
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;
typedef long long i64;

static u32 sum3(u32 a, u32 b, u32 c) { return a + b + c; }
static i64 twice(i64 a) { return a + a; }
static long sgn(long a, int b) { return a * b; }

static u16 g = 0xfffe;

int
main(void)
{
	u8 k = 200;
	short s = -3;
	u16 x = g;
	u32 r;
	int i, t = 0;

	r = sum3(0x12345678UL, x, k);
	if(r != 0x12345678UL + 0xfffeUL + 200)
		return 1;
	for(i = 0; i < 3; i++)
		t += sgn(s, i + 1) == -3L * (i + 1);
	if(t != 3)
		return 2;
	if(twice(s) != -6 || twice(x) != 0x1fffc || twice(0x123456789LL) != 0x2468acf12LL)
		return 3;
	{
		u32 w = x;		/* widened here, */
		u16 y = x + 7, z = y * 3;	/* other values between, */

		if(sum3(w, y, z) != 0xfffeUL + 5 + 15)	/* passed here */
			return 4;
	}
	return 0;
}
