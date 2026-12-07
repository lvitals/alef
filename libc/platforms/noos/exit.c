/*
 * The end of a program where there is no operating system: exit()
 * runs the atexit functions and flushes stdio, then _Exit() hands the
 * status to the platform (libalef's __alef_exit). abort() ends the
 * program at once, with the status a shell reports for SIGABRT.
 */
#include <stdlib.h>
#include "libc.h"

void __alef_exit(int);

static void dummy(void)
{
}

weak_alias(dummy, __funcs_on_exit);
weak_alias(dummy, __stdio_exit);

_Noreturn void exit(int code)
{
	__funcs_on_exit();
	__stdio_exit();
	_Exit(code);
}

_Noreturn void _Exit(int code)
{
	__alef_exit(code);
	for (;;);
}

_Noreturn void abort(void)
{
	_Exit(128 + 6);
}
