/*
 * __int128 arithmetic for alefc: the compiler represents `__int128` as
 * `{ unsigned long lo; long hi; }` (alef-cc/decl.c int128type(), the same
 * SysV layout and register classification as GCC's) and lowers each
 * operator to one of these helpers (alef-cc/type.c i128op()). Plain C on
 * 64-bit halves, so the Alef libc (built by alefc itself) and libalefrt
 * (libalef/rt/posix/alef/int128.c includes this file) share it.
 */
typedef struct A128 A128;
struct A128
{
	unsigned long long	lo;
	unsigned long long	hi;
};

static A128
mk(unsigned long long lo, unsigned long long hi)
{
	A128 r;

	r.lo = lo;
	r.hi = hi;
	return r;
}

A128 __alef_i128_add(A128 a, A128 b) { return mk(a.lo + b.lo, a.hi + b.hi + (a.lo + b.lo < a.lo)); }
A128 __alef_i128_sub(A128 a, A128 b) { return mk(a.lo - b.lo, a.hi - b.hi - (a.lo < b.lo)); }
A128 __alef_i128_and(A128 a, A128 b) { return mk(a.lo & b.lo, a.hi & b.hi); }
A128 __alef_i128_or(A128 a, A128 b) { return mk(a.lo | b.lo, a.hi | b.hi); }
A128 __alef_i128_xor(A128 a, A128 b) { return mk(a.lo ^ b.lo, a.hi ^ b.hi); }

static A128
neg(A128 a)
{
	return __alef_i128_sub(mk(0, 0), a);
}

/* 64 x 64 -> 128 */
static A128
mul64(unsigned long long a, unsigned long long b)
{
	unsigned long long a0, a1, b0, b1, p00, p01, p10, p11, mid;

	a0 = a & 0xffffffffULL; a1 = a >> 32;
	b0 = b & 0xffffffffULL; b1 = b >> 32;
	p00 = a0 * b0;
	p01 = a0 * b1;
	p10 = a1 * b0;
	p11 = a1 * b1;
	mid = (p00 >> 32) + (p01 & 0xffffffffULL) + (p10 & 0xffffffffULL);
	return mk((mid << 32) | (p00 & 0xffffffffULL),
		p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32));
}

A128
__alef_i128_mul(A128 a, A128 b)
{
	A128 r;

	r = mul64(a.lo, b.lo);
	r.hi += a.lo * b.hi + a.hi * b.lo;
	return r;
}

A128
__alef_i128_shl(A128 a, int n)
{
	n &= 127;
	if(n == 0)
		return a;
	if(n >= 64)
		return mk(0, a.lo << (n - 64));
	return mk(a.lo << n, a.hi << n | a.lo >> (64 - n));
}

A128
__alef_i128_shr(A128 a, int n)	/* logical */
{
	n &= 127;
	if(n == 0)
		return a;
	if(n >= 64)
		return mk(a.hi >> (n - 64), 0);
	return mk(a.lo >> n | a.hi << (64 - n), a.hi >> n);
}

A128
__alef_i128_sar(A128 a, int n)	/* arithmetic */
{
	unsigned long long s;

	n &= 127;
	if(n == 0)
		return a;
	s = (a.hi >> 63) ? ~0ULL : 0;
	if(n >= 64)
		return mk(n == 64 ? a.hi : (a.hi >> (n - 64)) | (s << (128 - n)), s);
	return mk(a.lo >> n | a.hi << (64 - n), (a.hi >> n) | (s << (64 - n)));
}

int
__alef_i128_cmpu(A128 a, A128 b)
{
	if(a.hi != b.hi)
		return a.hi < b.hi ? -1 : 1;
	if(a.lo != b.lo)
		return a.lo < b.lo ? -1 : 1;
	return 0;
}

int
__alef_i128_cmps(A128 a, A128 b)
{
	long long ah, bh;

	ah = (long long)a.hi;
	bh = (long long)b.hi;
	if(ah != bh)
		return ah < bh ? -1 : 1;
	return __alef_i128_cmpu(mk(a.lo, 0), mk(b.lo, 0));
}

int
__alef_i128_nz(A128 a)
{
	return (a.lo | a.hi) != 0;
}

/* unsigned a / b and a % b (b != 0): shift-subtract */
static A128
udivmod(A128 a, A128 b, A128 *rem)
{
	A128 q, r;
	int i;

	if(a.hi == 0 && b.hi == 0){
		*rem = mk(a.lo % b.lo, 0);
		return mk(a.lo / b.lo, 0);
	}
	q = mk(0, 0);
	r = mk(0, 0);
	for(i = 127; i >= 0; i--){
		r = __alef_i128_shl(r, 1);
		r.lo |= (i >= 64 ? a.hi >> (i - 64) : a.lo >> i) & 1;
		if(__alef_i128_cmpu(r, b) >= 0){
			r = __alef_i128_sub(r, b);
			if(i >= 64)
				q.hi |= 1ULL << (i - 64);
			else
				q.lo |= 1ULL << i;
		}
	}
	*rem = r;
	return q;
}

A128
__alef_i128_divu(A128 a, A128 b)
{
	A128 r;

	return udivmod(a, b, &r);
}

A128
__alef_i128_modu(A128 a, A128 b)
{
	A128 r;

	udivmod(a, b, &r);
	return r;
}

/* signed: truncating toward zero, remainder takes the dividend's sign */
static A128
sdivmod(A128 a, A128 b, A128 *rem)
{
	A128 q, r;
	int na, nb;

	na = a.hi >> 63;
	nb = b.hi >> 63;
	if(na)
		a = neg(a);
	if(nb)
		b = neg(b);
	q = udivmod(a, b, &r);
	if(na)
		r = neg(r);
	*rem = r;
	if(na != nb)
		q = neg(q);
	return q;
}

A128
__alef_i128_divs(A128 a, A128 b)
{
	A128 r;

	return sdivmod(a, b, &r);
}

A128
__alef_i128_mods(A128 a, A128 b)
{
	A128 r;

	sdivmod(a, b, &r);
	return r;
}

A128 __alef_i128_froms(long long v) { return mk((unsigned long long)v, v < 0 ? ~0ULL : 0); }
A128 __alef_i128_fromu(unsigned long long v) { return mk(v, 0); }

double
__alef_i128_utof(A128 a)
{
	return (double)a.hi * 18446744073709551616.0 + (double)a.lo;
}

double
__alef_i128_tof(A128 a)
{
	if(a.hi >> 63)
		return -__alef_i128_utof(neg(a));
	return __alef_i128_utof(a);
}

A128
__alef_i128_ufromf(double d)
{
	unsigned long long hi;

	if(!(d >= 1.0))		/* also NaN */
		return mk(d >= 0 ? (unsigned long long)d : 0, 0);
	hi = (unsigned long long)(d / 18446744073709551616.0);
	return mk((unsigned long long)(d - (double)hi * 18446744073709551616.0), hi);
}

A128
__alef_i128_fromf(double d)
{
	if(d < 0)
		return neg(__alef_i128_ufromf(-d));
	return __alef_i128_ufromf(d);
}
