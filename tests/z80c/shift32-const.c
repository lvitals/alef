/* 32-bit shifts by a constant (bytes moved, then bits), signed and
 * unsigned, whole or read as 8 or 16 bits, against shifts by a variable
 * count
 * expect: 0
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;
typedef long i32;

static volatile int z = 0;

#define CHECK(k) \
	if((x >> k) != (x >> (z + k)) || (x << k) != (x << (z + k)) || \
	   (s >> k) != (s >> (z + k)) || (s << k) != (s << (z + k)) || \
	   (u8)(x >> k) != (u8)(x >> (z + k)) || (u16)(x >> k) != (u16)(x >> (z + k)) || \
	   (u16)(s >> k) != (u16)(s >> (z + k)) || (u8)(x << k) != (u8)(x << (z + k))) \
		return k + 1;

static int
check(u32 x, i32 s)
{
	CHECK(1) CHECK(2) CHECK(3) CHECK(4) CHECK(5) CHECK(6) CHECK(7) CHECK(8)
	CHECK(9) CHECK(10) CHECK(11) CHECK(12) CHECK(13) CHECK(14) CHECK(15) CHECK(16)
	CHECK(17) CHECK(18) CHECK(19) CHECK(20) CHECK(21) CHECK(22) CHECK(23) CHECK(24)
	CHECK(25) CHECK(26) CHECK(27) CHECK(28) CHECK(29) CHECK(30) CHECK(31)
	return 0;
}

int
main(void)
{
	int r;

	if((r = check(0x89abcdefUL, (i32)0x89abcdefUL)) != 0)
		return r;
	if((r = check(0x12345678UL, 0x12345678L)) != 0)
		return 40 + r;
	if((u8)(0x89abcdefUL >> 7) != 0x9b || (u16)(0xfedc0000UL >> 16) != 0xfedc)
		return 90;
	return 0;
}
