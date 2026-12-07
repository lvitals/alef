/* AND/OR/XOR with a constant, byte by byte: a byte the operation
 * leaves alone, a byte of all ones or zeros, one bit (SET/RES on the
 * Z80), and the rest. Operands are parameters so nothing folds. The
 * exit code is the first wrong case, 0 when all hold. */
extern void exit(int);

int	fail;

void
check(int n, int got, int want)
{
	if(got != want && fail == 0)
		fail = n;
}

int	orc(int x) { return x | 0x0004; }
int	orh(int x) { return x | 0x0100; }
int	orff(int x) { return x | 0x00ff; }
int	ormix(int x) { return x | 0x3005; }
int	andc(int x) { return x & ~0x0004; }
int	andh(int x) { return x & 0x7fff; }
int	and0(int x) { return x & 0xff00; }
int	andmix(int x) { return x & 0x0f3c; }
int	xorc(int x) { return x ^ 0x0080; }
int	xorff(int x) { return x ^ 0xff00; }
int	xormix(int x) { return x ^ 0x5a03; }
byte	borc(byte x) { return x | 0x40; }
byte	bandc(byte x) { return x & 0xdf; }
byte	bxorc(byte x) { return x ^ 0x0f; }

/* (x & m) tested and branched on, without the AND's value */
int	tlo(int x) { if((x & 0x0030) == 0) return 1; return 2; }
int	thi(int x) { if((x & 0x0c00) != 0) return 3; return 4; }
int	tboth(int x) { if((x & 0x0101) == 0) return 5; return 6; }
int	tbit(int x) { if((x & 0x0200) != 0) return 7; return 8; }
int	tbyte(byte x) { if((x & 0x81) == 0) return 9; return 10; }

void
main(void)
{
	int v;

	v = 0x1234;
	check(1, orc(v), 0x1234 | 0x0004);
	check(2, orh(v), 0x1334);
	check(3, orff(v), 0x12ff);
	check(4, ormix(v), 0x1234 | 0x3005);
	check(5, andc(0x1236), 0x1232);
	check(6, andh(0x7234), 0x7234);
	check(7, and0(v), 0x1200);
	check(8, andmix(v), 0x1234 & 0x0f3c);
	check(9, xorc(v), 0x12b4);
	check(10, xorff(v), 0x1234 ^ 0xff00);
	check(11, xormix(v), 0x1234 ^ 0x5a03);
	check(12, borc(0x01), 0x41);
	check(13, bandc(0xff), 0xdf);
	check(14, bxorc(0x3c), 0x33);
	check(15, andc(-1), -1 & ~4);
	check(16, tlo(0x1204), 1);
	check(17, tlo(0x0010), 2);
	check(18, thi(0x0400), 3);
	check(19, thi(0x03ff), 4);
	check(20, tboth(0x1010), 5);
	check(21, tboth(0x0100), 6);
	check(22, tboth(0x0001), 6);
	check(23, tbit(0x0200), 7);
	check(24, tbit(0x0100), 8);
	check(25, tbyte(0x7e), 9);
	check(26, tbyte(0x80), 10);
	exit(fail);
}
