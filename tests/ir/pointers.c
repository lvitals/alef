/* Pointer stepping and differences, unsigned compare/divide, widening,
 * float conversion, _Bool, indirect calls, do-while and goto. */
typedef unsigned long size_t;

size_t len(const char *s)
{
	const char *p = s;

	while(*p)
		p++;
	return p - s;
}

int sumto(int *a, int n, int (*f)(int))
{
	int *end = a + n, r = 0;

	do {
		r += f(*a++);
	} while(a < end);
	if(r < 0)
		goto out;
	r = (unsigned)r / 3u;
out:
	return r;
}

double mix(long x, unsigned char c, _Bool b)
{
	_Bool nz = x;

	return (double)x + c + b + nz;
}
