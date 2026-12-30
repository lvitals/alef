/* unsigned short and narrow bitfields promote to int, not to unsigned; a
 * shift has the type of its left operand; a constant signed shift is
 * arithmetic at every width */
unsigned short us = 5, max = 65535;
short ss = 5;
int i = -100;
unsigned u = 1;
unsigned long ul = 3;
long l;
struct B { unsigned a : 3; unsigned short b; } b = { 5, 7 };
long shifted = -0x100000000l >> 4;

#define T(k, e, want) if((l = (e)) != (want)) return k

int main(void)
{
	int n;

	T(1, us ^ i, -103);
	T(2, us * i, -500);
	T(3, us + i, -95);
	T(4, us - 6, -1);
	T(5, -us, -5);
	T(6, (us - 6) / 2, 0);
	T(7, (us - 6) >> 1, -1);
	T(8, us < i, 0);
	T(9, us > -1, 1);
	T(10, u ? i : us, -100);
	T(11, b.a - 8, -3);
	T(12, b.b - 8, -1);
	T(13, i >> u, -50);
	T(14, i << ul, -800);
	T(15, us << 1l, 10);
	T(16, u << 31, 2147483648l);
	T(17, -1l << u, -2);
	n = i;
	n >>= u;
	T(18, n, -50);
	n <<= ul;
	T(19, n, -400);
	us -= 6;
	T(20, us, 65535);
	us /= -5;
	T(21, us, 52429);
	T(22, shifted, -268435456);
	T(23, -100l >> 2, -25);
	T(24, ~0ul >> 60, 15);
	T(25, max >> 1, 32767);
	return sizeof(us + us) != sizeof(int) || sizeof(i << ul) != sizeof(int);
}
