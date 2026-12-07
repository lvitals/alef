/*
 * RV64 soft-float runtime (IEEE754 binary64) + Inf().
 * Source: runtime/bare/riscv64/rtsoft.l — linked into every
 * -march=riscv64 native test (see run-riscv64-native-tests.sh).
 * Args/results travel in a0/a1 as unsigned long bit patterns of a double.
 *
 * Note: Alef enums are 32-bit — never put 64-bit IEEE masks in enum {}.
 */
typedef unsigned long u64;
typedef long s64;

static u64
dsign(void)
{
	return (u64)1 << 63;
}

static u64
dexpm(void)
{
	return (u64)0x7ff << 52;
}

static u64
dmanm(void)
{
	return ((u64)1 << 52) - 1;
}

static u64
dimp1(void)
{
	return (u64)1 << 52;
}

u64
Inf(int s)
{
	u64 v;

	v = dexpm();
	if(s < 0)
		v = v | dsign();
	return v;
}

static int
fisnan(u64 x)
{
	return ((x & dexpm()) == dexpm()) && ((x & dmanm()) != 0);
}

static int
fisinf(u64 x)
{
	return ((x & dexpm()) == dexpm()) && ((x & dmanm()) == 0);
}

static int
fiszero(u64 x)
{
	return (x & ~dsign()) == 0;
}

static void
funpack(u64 x, int *sign, int *exp, u64 *man)
{
	*sign = (x & dsign()) != 0;
	*exp = (int)((x & dexpm()) >> 52);
	*man = x & dmanm();
	if(*exp != 0 && *exp != 0x7ff)
		*man = *man | dimp1();
}

static u64
fpack(int sign, int exp, u64 man)
{
	u64 r;

	man = man & dmanm();
	r = ((u64)(exp & 0x7ff) << 52) | man;
	if(sign)
		r = r | dsign();
	return r;
}

u64
__rv_dneg(u64 a)
{
	return a ^ dsign();
}

int
__rv_dcmp(u64 a, u64 b)
{
	int sa, sb;

	if(fisnan(a) || fisnan(b))
		return 2;	/* unordered: every ordered compare is false */
	if(fiszero(a) && fiszero(b))
		return 0;
	sa = (a & dsign()) != 0;
	sb = (b & dsign()) != 0;
	if(sa != sb)
		return sa ? -1 : 1;
	if(a == b)
		return 0;
	if(sa)
		return (a > b) ? -1 : 1;
	return (a < b) ? -1 : 1;
}

u64
__rv_i2d(s64 x)
{
	int sign, lz, exp;
	u64 abs, man;

	if(x == 0)
		return 0;
	sign = 0;
	abs = (u64)x;
	if(x < 0) {
		sign = 1;
		abs = (u64)(-x);
	}
	lz = 0;
	man = abs;
	while((man & ((u64)1 << 63)) == 0) {
		man = man << 1;
		lz = lz + 1;
	}
	exp = 63 - lz + 1023;
	/* man currently has leading 1 at bit 63; shift to bit 52 */
	man = man >> 11;
	return fpack(sign, exp, man);
}

s64
__rv_d2i(u64 a)
{
	int sign, exp, sh;
	u64 man;
	s64 r;

	funpack(a, &sign, &exp, &man);
	if(exp == 0 || exp == 0x7ff)
		return 0;
	sh = exp - 1023 - 52;
	if(sh >= 0) {
		if(sh > 62)
			return sign ? (s64)((u64)1 << 63) : (s64)((((u64)1 << 63) - 1));
		man = man << sh;
	}else{
		if(sh < -63)
			return 0;
		man = man >> (-sh);
	}
	r = (s64)man;
	if(sign)
		r = -r;
	return r;
}

u64
__rv_dadd(u64 a, u64 b)
{
	int sa, sb, ea, eb, exp, sign, diff;
	u64 ma, mb, rman;

	if(fisnan(a) || fisnan(b))
		return dexpm() | ((u64)1 << 51);	/* qNaN */
	if(fisinf(a) || fisinf(b)) {
		if(fisinf(a) && fisinf(b) && ((a ^ b) & dsign()))
			return dexpm() | ((u64)1 << 51);
		return fisinf(a) ? a : b;
	}
	if(fiszero(a))
		return fiszero(b) ? (a & b & dsign()) : b;
	if(fiszero(b))
		return a;
	funpack(a, &sa, &ea, &ma);
	funpack(b, &sb, &eb, &mb);
	if(ea < eb) {
		int ts; u64 tm; int te;
		ts = sa; sa = sb; sb = ts;
		tm = ma; ma = mb; mb = tm;
		te = ea; ea = eb; eb = te;
	}
	diff = ea - eb;
	if(diff > 60)
		return fpack(sa, ea, ma);
	mb = mb >> diff;
	exp = ea;
	if(sa == sb) {
		rman = ma + mb;
		sign = sa;
		if(rman & ((u64)1 << 53)) {
			rman = rman >> 1;
			exp = exp + 1;
		}
	}else{
		if(ma >= mb) {
			rman = ma - mb;
			sign = sa;
		}else{
			rman = mb - ma;
			sign = sb;
		}
		if(rman == 0)
			return 0;
		while((rman & dimp1()) == 0 && exp > 0) {
			rman = rman << 1;
			exp = exp - 1;
		}
	}
	if(exp >= 0x7ff)
		return Inf(sign ? -1 : 1);
	if(exp <= 0)
		return 0;
	return fpack(sign, exp, rman);
}

u64
__rv_dsub(u64 a, u64 b)
{
	return __rv_dadd(a, b ^ dsign());
}

u64
__rv_dmul(u64 a, u64 b)
{
	int sa, sb, ea, eb, exp, sign;
	u64 ma, mb, hi, lo, rman;
	u64 a0, a1, b0, b1, p0, p1, p2, p3, mid;

	if(fisnan(a) || fisnan(b))
		return dexpm() | ((u64)1 << 51);
	funpack(a, &sa, &ea, &ma);
	funpack(b, &sb, &eb, &mb);
	sign = sa ^ sb;
	if(ea == 0x7ff || eb == 0x7ff) {
		if(fiszero(a) || fiszero(b))
			return dexpm() | ((u64)1 << 51);
		return Inf(sign ? -1 : 1);
	}
	if(ea == 0 || eb == 0)
		return sign ? dsign() : 0;
	exp = ea + eb - 1023;
	/* 53x53 -> 106-bit product via 32-bit parts */
	a0 = ma & 0xffffffffUL;
	a1 = ma >> 32;
	b0 = mb & 0xffffffffUL;
	b1 = mb >> 32;
	p0 = a0 * b0;
	p1 = a0 * b1;
	p2 = a1 * b0;
	p3 = a1 * b1;
	mid = (p0 >> 32) + (p1 & 0xffffffffUL) + (p2 & 0xffffffffUL);
	lo = (p0 & 0xffffffffUL) | (mid << 32);
	hi = p3 + (p1 >> 32) + (p2 >> 32) + (mid >> 32);
	/*
	 * 53x53 product lives in bits [0,105] of hi:lo. Align assuming
	 * the leading 1 is at bit 104 (-> mantissa bit 52); if it was
	 * actually at bit 105, bit 53 of rman is set and we renormalize.
	 */
	rman = (hi << 12) | (lo >> 52);
	if(rman & ((u64)1 << 53)) {
		rman = rman >> 1;
		exp = exp + 1;
	}
	if(exp >= 0x7ff)
		return Inf(sign ? -1 : 1);
	if(exp <= 0)
		return sign ? dsign() : 0;
	return fpack(sign, exp, rman);
}

u64
__rv_ddiv(u64 a, u64 b)
{
	int sa, sb, ea, eb, exp, sign, i;
	u64 ma, mb, q, rem, rman;

	if(fisnan(a) || fisnan(b))
		return dexpm() | ((u64)1 << 51);
	funpack(a, &sa, &ea, &ma);
	funpack(b, &sb, &eb, &mb);
	sign = sa ^ sb;
	if(fiszero(b)) {
		if(fiszero(a))
			return dexpm() | ((u64)1 << 51);
		return Inf(sign ? -1 : 1);
	}
	if(fiszero(a))
		return sign ? dsign() : 0;
	if(ea == 0x7ff) {
		if(eb == 0x7ff)
			return dexpm() | ((u64)1 << 51);
		return Inf(sign ? -1 : 1);
	}
	if(eb == 0x7ff)
		return sign ? dsign() : 0;
	exp = ea - eb + 1023;
	/* restoring division of 53-bit mantissas -> 53-bit quotient */
	rem = ma;
	q = 0;
	for(i = 0; i < 53; i = i + 1) {
		q = q << 1;
		if(rem >= mb) {
			rem = rem - mb;
			q = q | 1;
		}
		rem = rem << 1;
	}
	rman = q;
	if(rman & ((u64)1 << 53)) {
		rman = rman >> 1;
		exp = exp + 1;
	}else{
		while((rman & dimp1()) == 0 && exp > 1 && rman != 0) {
			rman = rman << 1;
			exp = exp - 1;
		}
	}
	if(exp >= 0x7ff)
		return Inf(sign ? -1 : 1);
	if(exp <= 0)
		return sign ? dsign() : 0;
	return fpack(sign, exp, rman);
}
