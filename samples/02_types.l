/*
 * Alef's scalar types and arrays. `byte` replaces C's `char` (always
 * unsigned); `int`/`lint` are guaranteed at least 32/64 bits; `float`
 * is always double precision; there is no separate C-style `double`.
 * Every integer width also has an unsigned counterpart (`u` prefix).
 */
#include <alef.h>

void
main(void)
{
	byte	b;		/* 8-bit, unsigned */
	sint	s;		/* short int */
	int	    i;		/* >= 32 bits */
	lint	l;		/* >= 64 bits */
	uint	u;		/* unsigned int */
	usint	us;		/* unsigned short */
	ulint	ul;		/* unsigned long */
	float	f;		/* always double precision */
	byte	*name;	/* pointer to byte: Alef's "string" idiom */
	int	nums[5];	/* fixed-size array */
	int	j;

	b = 'A';
	s = -1000;
	i = 42;
	l = 1000000000000;
	u = 42;
	us = 1000;
	ul = 1000000000000;
	f = 3.5;
	name = "hello";

	for(j = 0; j < 5; j++)
		nums[j] = j*j;

	print("%c %d %d %ld %d\n", b, s, i, l, u);
	print("%d %ld %g\n", us, ul, f);
	print("%s\n", name);
	for(j = 0; j < 5; j++)
		print("%d ", nums[j]);
	print("\n");

	/* explicit conversion between scalar types uses a C-style cast */
	f = (float) i;
	i = (int) f;
}
