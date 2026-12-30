/* A heap sort of longs: compares, exchanges, small functions in a loop. */
#include <stdio.h>

enum { N = 400000 };

static long v[N];

static void
swap(long *a, long *b)
{
	long t;

	t = *a;
	*a = *b;
	*b = t;
}

static void
sift(long *a, int lo, int n)
{
	int c;

	while((c = 2 * lo + 1) < n) {
		if(c + 1 < n && a[c + 1] > a[c])
			c++;
		if(a[lo] >= a[c])
			return;
		swap(&a[lo], &a[c]);
		lo = c;
	}
}

int
main(void)
{
	unsigned long x;
	unsigned long h;
	int i, n;

	x = 88172645463325252UL;
	for(i = 0; i < N; i++) {
		x ^= x << 13;
		x ^= x >> 7;
		x ^= x << 17;
		v[i] = (long)(x >> 1);
	}
	for(i = N / 2 - 1; i >= 0; i--)
		sift(v, i, N);
	for(n = N - 1; n > 0; n--) {
		swap(&v[0], &v[n]);
		sift(v, 0, n);
	}
	h = 0;
	for(i = 0; i < N; i++) {
		if(i > 0 && v[i - 1] > v[i])
			return 1;
		h = h * 31 + (unsigned long)v[i] % 1000;
	}
	printf("%lu\n", h);
	return 0;
}
