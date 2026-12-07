#include <stdarg.h>
static long double sumld(int n, ...)
{
	va_list ap;
	long double s;
	int i;

	va_start(ap, n);
	s = 0;
	for(i = 0; i < n; i++)
		s += va_arg(ap, long double);
	va_end(ap);
	return s;
}
int main(void)
{
	long double x = sumld(2, 1.5L, 2.5L);
	return (x > 3.9L && x < 4.1L) ? 0 : 1;
}
