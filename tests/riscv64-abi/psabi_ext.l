/*
 * RV64 psABI: an integer scalar narrower than XLEN crosses a call
 * widened by its own signedness to 32 bits, then sign-extended to 64 -
 * so a 32-bit `uint` with bit 31 set travels as 0xffffffff8xxxxxxx,
 * while byte/usint stay zero-extended and sint sign-extended. Checked
 * both ways against hand-written assembly (psabi_ext.s), which only
 * reports raw registers: arguments in a0..a7 and on the stack, return
 * values, and alefc functions called from outside. Exit: the number of
 * the first failing check, 0 when all hold.
 */
extern void exit(int);

lint	rv_raw(uint);
lint	rv_rawb(byte);
lint	rv_raws(sint);
lint	rv_rawus(usint);
lint	rv_raw8(int, int, int, int, int, int, int, uint);
lint	rv_raw9(int, int, int, int, int, int, int, int, uint);
uint	rv_retu(void);
lint	rv_call(void*, lint);

uint
bump(uint x)
{
	return x + 1;
}

lint
widen(uint x)
{
	return x;
}

byte
binc(byte x)
{
	return x + 1;
}

sint
sdec(sint x)
{
	return x - 1;
}

void
main(void)
{
	lint big, w;
	uint u;
	lint sext;

	sext = (lint)0xffffffff80000001;
	big = (lint)1 << 32 | (lint)0x80000001;	/* bit 32 set: dirty if not re-extended */

	/* alefc -> outside: arguments */
	u = 0x7fffffff;
	u = u + 2;
	if(rv_raw(u) != sext)
		exit(1);
	if(rv_raw((uint)big) != sext)
		exit(2);
	if(rv_raw8(0, 0, 0, 0, 0, 0, 0, (uint)big) != sext)
		exit(3);
	if(rv_raw9(0, 0, 0, 0, 0, 0, 0, 0, (uint)big) != sext)
		exit(4);
	if(rv_rawb((byte)big) != 1)
		exit(5);
	big = (lint)0x1ff;
	if(rv_rawb((byte)big) != 0xff)
		exit(6);
	big = (lint)0x18000;
	if(rv_raws((sint)big) != (lint)0xffffffffffff8000)
		exit(7);
	if(rv_rawus((usint)big) != 0x8000)
		exit(8);

	/* outside -> alefc: a sign-extended return is still 0x80000001 */
	w = rv_retu();
	if(w != 0x80000001)
		exit(9);

	/* outside calls alefc: returns re-extended, arguments trusted */
	if(rv_call(bump, 0x7fffffff) != (lint)0xffffffff80000000)
		exit(10);
	if(rv_call(widen, (lint)0xffffffff80000000) != 0x80000000)
		exit(11);
	if(rv_call(binc, 0xff) != 0)
		exit(12);
	if(rv_call(sdec, (lint)0xffffffffffff8000) != 0x7fff)
		exit(13);
	if(rv_call(sdec, 0) != -1)
		exit(14);
	exit(0);
}
