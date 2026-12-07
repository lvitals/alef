/* byte results of int arithmetic (C promotes u8 operands): worked out
 * in 8 bits when only the low byte is kept - with wraparound, chains,
 * constants and shifts; and a sum also read whole stays 16-bit
 * expect: 0
 */
typedef unsigned char u8;
typedef signed char i8;

static u8 add(u8 a, u8 b) { return a + b; }
static u8 sub(u8 a, u8 b) { return a - b; }
static u8 mix(u8 a, u8 b, u8 c) { return ((a + b) ^ c) & 0x7c | (a << 3); }
static i8 neg(i8 a, i8 b) { return a - b - 1; }

static int
whole(u8 a, u8 b, u8 *low)
{
	int s = a + b;

	*low = s;
	return s;
}

int
main(void)
{
	u8 lo, buf[4] = { 250, 10, 3, 200 }, k;

	if(add(250, 10) != 4 || sub(3, 5) != 254 || add(1, 2) != 3)
		return 1;
	if(mix(0x93, 0x71, 0x0f) != (u8)((((0x93 + 0x71) ^ 0x0f) & 0x7c) | (0x93 << 3)))
		return 2;
	if(neg(-100, 100) != (i8)(-201) || neg(5, 3) != 1)
		return 3;
	if(whole(250, 10, &lo) != 260 || lo != 4)
		return 4;
	for(k = 0; k < 4; k++)
		buf[k] = buf[k] * 2 + k;
	if(buf[0] != 244 || buf[1] != 21 || buf[2] != 8 || buf[3] != 147)
		return 5;
	return 0;
}
