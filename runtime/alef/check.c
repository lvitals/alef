/*
 * libalef, portable: the default handler of a failed check.
 */
#include "rt.h"

void
ALEFcheckdflt(unsigned char *loc, unsigned char *msg)
{
	__alef_puts("alef: check failed: ");
	if(loc) {
		__alef_puts((char*)loc);
		__alef_puts(": ");
	}
	if(msg)
		__alef_puts((char*)msg);
	__alef_puts("\r\n");
	__alef_exit(1);
}

void	(*ALEFcheck)(unsigned char*, unsigned char*) = ALEFcheckdflt;
