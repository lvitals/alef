/* A pointer compared with an integer that is not a null pointer constant
 * (`s->v != NULL` with an integer member): accepted with a warning, as
 * gcc does, the integer converted to the pointer type. */
#include <stddef.h>
#include <stdio.h>

struct S { short v; };

int main(void)
{
	struct S zero = { 0 }, one = { 1 };
	char buf[4];
	char *p = buf;
	long at = (long)(buf + 2);

	if (zero.v != NULL || one.v == NULL) {
		printf("NULL\n");
		return 1;
	}
	if (p + 2 != at || !(p < at)) {
		printf("cmp\n");
		return 1;
	}
	return 0;
}
