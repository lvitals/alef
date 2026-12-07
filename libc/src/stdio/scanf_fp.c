#include "stdio_impl.h"
#include "floatscan.h"

/*
 * scanf's %e %f %g %a, out of vfscanf.c where the library is built with
 * __ALEF_STDIO_ON_DEMAND: a program that passes a pointer to a floating
 * object to a variadic function refers to __libc_fltscan (the compiler
 * does), which brings this - and the floating point scanner - in.
 */
char __libc_fltscan;

long double __scanf_floatscan(FILE *f, int prec, int pok)
{
	return __floatscan(f, prec, pok);
}
