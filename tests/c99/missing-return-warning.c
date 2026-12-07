/* Falling off the end of a non-void function is accepted with a warning,
 * as gcc does: only using the missing value is undefined. */
#include <stdio.h>

static int g;

static unsigned char set(int v)
{
	g = v;
}

int main(void)
{
	set(42);
	if (g != 42) {
		printf("g=%d\n", g);
		return 1;
	}
	printf("ok\n");
	return 0;
}
