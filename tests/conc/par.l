#include <alef.h>
/*
 * True parallel `par { … }` via ALEF_par (both native and C99 routes).
 */
void
main(void)
{
	int a, b;

	a = 0;
	b = 0;
	par {
		a = 1;
		b = 2;
	}
	print("%d %d\n", a, b);
}
