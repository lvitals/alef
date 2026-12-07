/* a copy is its source only while the source keeps its value: read
 * after the source is assigned, in another block, in a loop; 8, 16 and
 * 32 bits
 * expect: 0
 */
typedef unsigned char u8;
typedef unsigned long u32;

static int
keep(int v)
{
	int a = v;

	v = v + 10;
	return a * 2 + v;		/* the old v, then the new */
}

static u32
wide(u32 x)
{
	u32 c = x;
	u8 lo = (u8)(x >> 7);

	x += 0x10000;
	return c + x + lo;
}

static int
loop(u8 n)
{
	int s = 0, prev = 0, cur = 1;
	u8 i;

	for(i = 0; i < n; i++) {
		int t = cur;		/* copied, then cur changes */

		cur = cur + prev;
		prev = t;
		s += t;
	}
	return s;
}

static int
branch(int v, int k)
{
	int a = v;

	if(k)
		v = 0;
	return a + v;
}

int
main(void)
{
	if(keep(5) != 10 + 15)
		return 1;
	if(wide(0x12345678UL) != 0x12345678UL + 0x12355678UL + (u8)(0x12345678UL >> 7))
		return 2;
	if(loop(6) != 1 + 1 + 2 + 3 + 5 + 8)
		return 3;
	if(branch(7, 1) != 7 || branch(7, 0) != 14)
		return 4;
	return 0;
}
