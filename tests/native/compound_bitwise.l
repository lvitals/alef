/* `&=`/`|=`/`^=`/`<<=`/`>>=` - the bitwise/shift compound-assignment
 * family, previously entirely unimplemented (only `+=`/`-=`/`*=`
 * existed - the comment above this block used to say the base
 * AAND/AOR/AXOR/ASHL/ASHR/ASAR instructions didn't exist in the
 * encoder yet, but they'd already been added earlier this session for
 * plain `&`/`|`/`^`/`<<`/`>>` - this was just the compound-assignment
 * wiring catching up). `<<=`/`>>=` get real coverage of both lvalue
 * shapes (plain variable AND `*p <<=`/`>>=` through a pointer) since
 * the shift count's CL-fixed-register requirement makes the register
 * bookkeeping genuinely different from the shared AADD/ASUB/AIMUL/
 * AAND/AOR/AXOR shape the others reuse.
 *
 * a&=0x0f -> 0x0f. b|=0xf0 -> 0xff. c^=0x0f -> 0xf0. d<<=4 -> 48.
 * e>>=2 (signed, -32) -> -8. u>>=4 (unsigned, 0xf0000000) ->
 * 0x0f000000. *p &= 0x0f through a pointer -> 4. *q <<= 4 through a
 * pointer (the OIND branch's own separate register layout, since CL
 * has to stay free for the count while the pointer AND the current
 * value both need their own registers too) -> 48.
 * Expected: all eight true, one bit each -> 255. */
extern void exit(int);

void main(void)
{
	int a, b, c, d, e, f, g, *p, *q;
	unsigned int u;
	int r;

	a = 0xff;
	a &= 0x0f;
	b = 0x0f;
	b |= 0xf0;
	c = 0xff;
	c ^= 0x0f;
	d = 3;
	d <<= 4;
	e = -32;
	e >>= 2;
	u = 0xf0000000;
	u >>= 4;
	f = 100;
	p = &f;
	*p &= 0x0f;
	g = 3;
	q = &g;
	*q <<= 4;

	r = (a==0x0f) + (b==0xff)*2 + (c==0xf0)*4 + (d==48)*8 +
		(e==-8)*16 + (u==0x0f000000)*32 + (f==4)*64 + (g==48)*128;
	exit(r);
}
