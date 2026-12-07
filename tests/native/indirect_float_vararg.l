/* SysV requires AL to carry the number of XMM arguments for variadic calls,
 * including calls through a function pointer. */
#include <stdarg.h>
extern void exit(int);

double sumvar(int n, ...)
{
	va_list ap;
	double total;
	int i;

	va_start(ap, n);
	total = 0.0;
	for(i = 0; i < n; i = i + 1)
		total = total + va_arg(ap, double);
	va_end(ap);
	return total;
}

void main(void)
{
	double (*fp)(int, ...);

	fp = sumvar;
	exit((int)fp(3, 1.5, 2.5, 3.0));
}
