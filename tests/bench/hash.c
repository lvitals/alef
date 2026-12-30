/* Pointer walks and arithmetic with constants: shifts, multiplies, masks. */
#include <stdio.h>

enum { N = 4096 };

static char text[N + 1];

static unsigned
hash(const char *p)
{
	unsigned h;

	h = 5381;
	while(*p)
		h = h * 33 + (unsigned char)*p++;
	return h;
}

static unsigned
mix(unsigned x)
{
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return x & 0x7fffffff;
}

int
main(void)
{
	unsigned h, x;
	int i;

	x = 1;
	for(i = 0; i < N; i++) {
		x = mix(x);
		text[i] = (char)('a' + x % 26);
	}
	h = 0;
	for(i = 0; i < 8000; i++) {
		text[i % N] = (char)('a' + (i & 15));
		h ^= mix(hash(text) + (unsigned)i);
	}
	printf("%u\n", h);
	return 0;
}
