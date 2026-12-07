/* C99 _Bool: converting a scalar with a bit set above bit 7 must store 1,
 * not a truncated byte 0. vix statusbar: `bool status = opts & (1<<8)`. */
#include <stdio.h>
#include <stdbool.h>

enum { FLAG = 1 << 8 };

static bool from_and(int opts)
{
	return opts & FLAG;
}

static bool from_ptr(void *p)
{
	return p;
}

int main(void)
{
	int opts = FLAG;
	bool b = opts & FLAG;
	char c = opts & FLAG;

	if (!b) {
		printf("assign-and: got 0 want 1\n");
		return 1;
	}
	if (c != 0) {
		printf("char-truncate: got %d want 0\n", (int)c);
		return 1;
	}
	if (!from_and(FLAG)) {
		printf("return-and: got 0 want 1\n");
		return 1;
	}
	if (!(_Bool)FLAG) {
		printf("cast: got 0 want 1\n");
		return 1;
	}
	if (!from_ptr(&opts)) {
		printf("return-ptr: got 0 want 1\n");
		return 1;
	}
	if (from_ptr(0)) {
		printf("return-null: got 1 want 0\n");
		return 1;
	}
	printf("ok\n");
	return 0;
}
