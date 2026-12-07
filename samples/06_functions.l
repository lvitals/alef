/*
 * Function declaration/definition looks like C's: return type, then
 * name and parameter list on the next line (the compiler's own
 * convention, followed throughout this port too). A function must be
 * prototyped (or defined) before its first call in the same file.
 */
#include <alef.h>

int	fib(int n);		/* forward prototype: fib calls itself */

int
fib(int n)
{
	if(n < 2)
		return n;
	return fib(n-1) + fib(n-2);
}

int
max(int a, int b)
{
	if(a > b)
		return a;
	return b;
}

void
main(void)
{
	int i;

	for(i = 0; i < 8; i++)
		print("%d ", fib(i));
	print("\nmax(3,7) = %d\n", max(3, 7));
}
