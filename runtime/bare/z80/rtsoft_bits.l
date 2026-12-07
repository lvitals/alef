/*
 * Z80 soft runtime: the byte-level helpers of rtsoft_bits.h.
 */
#include "rtsoft_bits.h"

void
__z80_bcopy8(u8 *dst, u8 *src)
{
	int n;
	n = 8;
	while(n){
		*dst = *src;
		dst = dst + 1;
		src = src + 1;
		n = n - 1;
	}
}

void
__z80_bclear8(u8 *p)
{
	int n;
	n = 8;
	while(n){
		*p = 0;
		p = p + 1;
		n = n - 1;
	}
}

int
__z80_biszero8(u8 *p)
{
	int n;
	n = 8;
	while(n){
		if(*p != 0)
			return 0;
		p = p + 1;
		n = n - 1;
	}
	return 1;
}

u8 *
__z80_bskip(u8 *p, int n)
{
	while(n){
		p = p + 1;
		n = n - 1;
	}
	return p;
}

int
__z80_bcmp_u8(u8 *a, u8 *b)
{
	u8 *pa, *pb;
	int i;
	/* Use __z80_bskip — `a+7` would materialize 7 through __z80_acc. */
	pa = __z80_bskip(a, 7);
	pb = __z80_bskip(b, 7);
	i = 8;
	while(i){
		if(*pa < *pb)
			return -1;
		if(*pa > *pb)
			return 1;
		pa = pa - 1;
		pb = pb - 1;
		i = i - 1;
	}
	return 0;
}

void
__z80_bsetbit(u8 *p, int bit)
{
	u8 *q;
	q = __z80_bskip(p, bit >> 3);
	*q = *q | (1 << (bit & 7));
}

int
__z80_bgetbit(u8 *p, int bit)
{
	u8 *q;
	q = __z80_bskip(p, bit >> 3);
	return (*q >> (bit & 7)) & 1;
}

void
__z80_bshl1(u8 *p)
{
	int i, c, n;
	c = 0;
	i = 8;
	while(i){
		n = (*p >> 7) & 1;
		*p = (*p << 1) | c;
		c = n;
		p = p + 1;
		i = i - 1;
	}
}

void
__z80_bshr1(u8 *p)
{
	u8 *q;
	int i, c, n;
	q = __z80_bskip(p, 7);
	c = 0;
	i = 8;
	while(i){
		n = *q & 1;
		*q = (*q >> 1) | (c << 7);
		c = n;
		q = q - 1;
		i = i - 1;
	}
}

void
__z80_badd8(u8 *dst, u8 *a, u8 *b)
{
	int i, s, c;
	c = 0;
	i = 8;
	while(i){
		s = *a + *b + c;
		*dst = s & 255;
		c = s >> 8;
		dst = dst + 1;
		a = a + 1;
		b = b + 1;
		i = i - 1;
	}
}

void
__z80_bsub8(u8 *dst, u8 *a, u8 *b)
{
	int i, s, c;
	c = 0;
	i = 8;
	while(i){
		s = *a - *b - c;
		*dst = s & 255;
		c = (s < 0) ? 1 : 0;
		dst = dst + 1;
		a = a + 1;
		b = b + 1;
		i = i - 1;
	}
}

void
__z80_bnot8(u8 *p)
{
	int i;
	i = 8;
	while(i){
		*p = *p ^ 255;
		p = p + 1;
		i = i - 1;
	}
}

void
__z80_bneg8(u8 *p)
{
	u8 one[8];
	u8 *o;
	__z80_bnot8(p);
	__z80_bclear8(one);
	o = one;
	*o = 1;
	__z80_badd8(p, p, one);
}

u8 *
__z80_accbyte(int off)
{
	return __z80_bskip(__z80_acc, off);
}

u8 *
__z80_opbyte(int off)
{
	return __z80_bskip(__z80_op, off);
}
