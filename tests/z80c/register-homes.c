/* bytes of parameters and of loop variables kept in registers (B, C,
 * and D, E where the code leaves them alone), and a byte stepped in
 * place: a parameter assigned in the body, one live across a call, a
 * counter whose zero ends the loop and whose value is read after, the
 * wrap of a byte from 0 to 255 and back, a step whose result is also
 * used as a word, loops left from the middle
 * expect: 0
 */
typedef unsigned char u8;
typedef unsigned short u16;

static int calls;

static int
twice(int v)
{
	calls++;
	return v * 2;
}

static int
across(u8 a, u8 b, int k)
{
	int s = 0;

	while(a--) {
		s += twice(k) + b;	/* a, b and k live across the call */
		b++;
	}
	return s;
}

static u16
assigned(u16 v, u8 k)
{
	u16 old = v;

	if(k > 3)
		v = 1000;
	v += k;
	return v + old;
}

static u8
countdown(u8 n, u8 *last)
{
	u8 steps = 0;

	do {
		steps++;
		*last = n;
	} while(--n);
	return steps;
}

static u8
wrap(u8 v)
{
	u8 r = 0;

	v--;			/* 0 -> 255 */
	if(v == 255)
		r |= 1;
	v++;
	v++;			/* -> 1 */
	if(v == 1)
		r |= 2;
	return r;
}

static int
stepword(u8 v)
{
	int w = --v;		/* the stepped byte, read as a word too */

	return w * 3 + v;
}

static int
find(const u8 *p, u8 n, u8 want)
{
	u8 i;

	for(i = 0; i < n; i++) {
		if(p[i] == want)
			return i;
		if(p[i] == 0)
			break;
	}
	return -1;
}

static u16
mix(u16 a, u16 b, u8 n)
{
	u16 x = a, y = b;

	while(n--) {
		u16 t = x;

		x = y + (t >> 1);	/* words through HL and DE */
		y = t ^ x;
	}
	return x + y;
}

/* no locals at all: the parameter's bytes are fetched before the
 * first line that reads them */
static u8 g;

static void
setg(u8 v)
{
	g = v;
}

static u8
thrice(u8 v)
{
	return v + v + v;
}

static u16
sumto(const u8 *p, const u8 *end)
{
	u16 s = 0;

	while(p != end)
		s += *p++;
	return s;
}

static int
slen(const char *s)
{
	int n = 0;

	while(*s++)
		n++;
	return n;
}

static void
fill(u8 *d, u8 v, u8 n)
{
	while(n--)
		*d++ = v;
}

int
main(void)
{
	static const u8 t[] = { 4, 8, 15, 16, 23, 42, 0, 99 };
	u8 last = 77;

	if(across(3, 10, 5) != (10 + 10) + (10 + 11) + (10 + 12) || calls != 3)
		return 1;
	if(assigned(7, 2) != 9 + 7 || assigned(7, 9) != 1009 + 7)
		return 2;
	if(countdown(5, &last) != 5 || last != 1)
		return 3;
	if(wrap(0) != 3)
		return 4;
	if(stepword(10) != 9 * 3 + 9 || stepword(0) != 255 * 3 + 255)
		return 5;
	if(find(t, 8, 23) != 4 || find(t, 8, 99) != -1 || find(t, 3, 16) != -1)
		return 6;
	if(mix(100, 7, 0) != 107 || mix(100, 7, 1) != 57 + (100 ^ 57) ||
	   mix(0x8000, 0x7FFF, 3) != mix(0x8000, 0x7FFF, 3))
		return 7;
	setg(66);
	if(g != 66 || thrice(7) != 21 || thrice(100) != (u8)300)
		return 8;
	if(sumto(t, t + 6) != 108 || sumto(t, t) != 0)
		return 9;
	if(slen("") != 0 || slen("msxdos") != 6)
		return 10;
	{
		u8 buf[6];

		buf[0] = buf[5] = 9;
		fill(buf + 1, 0x5A, 4);
		if(buf[0] != 9 || buf[1] != 0x5A || buf[4] != 0x5A || buf[5] != 9)
			return 11;
	}
	return 0;
}
