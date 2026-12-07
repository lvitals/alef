/* 32-bit sums, differences, products and bitwise results of values
 * widened from 8 and 16 bits, signed and not, kept in a variable across
 * a loop (copied into it)
 * expect: 0
 */
typedef unsigned char u8;
typedef signed char i8;
typedef unsigned short u16;
typedef long i32;
typedef unsigned long u32;

static volatile short sv[] = { -30000, 12345, -1, 7 };
static volatile u16 uv[] = { 65535, 40000, 1, 0 };
static volatile i8 bv[] = { -128, 127, -1, 5 };

int
main(void)
{
	i32 r = 0;
	u32 u = 0;
	int k;

	for(k = 0; k < 4; k++) {
		r += sv[k];
		r -= bv[k];
		u += uv[k];
		u ^= (u8)bv[k];
		r = r * 3 + (i32)sv[k];
	}
	{
		i32 e = 0;
		u32 f = 0;

		for(k = 0; k < 4; k++) {
			e = e + (long)sv[k];
			e = e - (long)bv[k];
			f = f + (unsigned long)uv[k];
			f = f ^ (unsigned long)(unsigned char)bv[k];
			e = e * 3L + (long)sv[k];
		}
		if(r != e || u != f)
			return 1;
	}
	if(r != -2788631L || u != 105275UL)	/* worked out apart */
		return 2;
	return 0;
}
