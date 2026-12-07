/*
 * Grammar coverage: `...` used as a pointer over 60 arguments (over
 * the former limit of 16 copied slots and, natively, of 32 arguments
 * per call).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
int
sum(int n, ...)
{
	int i, t;

	t = 0;
	for(i = 0; i < n; i++)
		t += ((int*)...)[i];
	return t;
}
void
main(void)
{
	print("%d\n", sum(60, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60));
}
