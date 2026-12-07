/* a variable read and then stepped (v++, *p++), a value computed into
 * its variable, and a byte counter kept in a register through a loop:
 * the step after the read, the old value where it was read; a
 * parameter assigned a constant on one path only; a stepped pointer
 * whose old value goes to a call with other arguments; the step of a
 * value a call returns in tail position
 * expect: 0
 */
typedef unsigned char u8;

static u8
same(const u8 *a, const u8 *b, u8 n)
{
	do {
		if(*a++ != *b++)
			return 0;
	} while(--n);
	return 1;
}

static int
sum(const u8 *p, u8 n)
{
	int s = 0;

	while(n--)
		s += *p++;
	return s;
}

static int
old(int v)
{
	int a = v++;
	int b = v++;

	return a * 100 + b * 10 + v;	/* 5: 500 + 60 + 7 */
}

static int
onepath(int v, int k)
{
	int a = v;

	if(k)
		v = 0;
	return a + v;
}

static int got[3];

static void
take(int a, int b, int c)
{
	got[0] = a;
	got[1] = b;
	got[2] = c;
}

static const u8 *
feed(const u8 *p)
{
	take(1, *p++, 3);
	take(got[1] + 1, *p++, 3);
	return p;
}

static int
twice(int v)
{
	return v * 2;
}

static int
tail(int v)
{
	return twice(v++);
}

static void
copy(u8 *d, const u8 *s)
{
	while((*d++ = *s++) != 0)
		;
}

int
main(void)
{
	static const u8 x[] = "abcdefghijk", y[] = "abcdefghijk", z[] = "abcdefghijX";
	static const u8 f[] = { 7, 9, 11, 13 };
	u8 buf[12];

	if(!same(x, y, 11) || same(x, z, 11) || !same(x, z, 10))
		return 1;
	if(sum(f, 4) != 40 || sum(f, 0) != 0)
		return 2;
	if(old(5) != 567)
		return 3;
	if(onepath(7, 1) != 7 || onepath(7, 0) != 14)
		return 4;
	if(feed(f) != f + 2 || got[0] != 8 || got[1] != 9 || got[2] != 3)
		return 5;
	if(tail(21) != 42)
		return 6;
	copy(buf, x);
	if(!same(buf, x, 12))
		return 7;
	return 0;
}
