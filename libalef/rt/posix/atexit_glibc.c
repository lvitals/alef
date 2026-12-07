/*
 * glibc exposes __cxa_atexit from libc.so.6, but keeps its public atexit()
 * wrapper in libc_nonshared.a.  alef-ld consumes Obj6 archives and therefore
 * cannot pull that ELF archive member into an otherwise dynamic link.
 *
 * Supply the ABI bridge from the dynamic Alef runtime instead.  This file is
 * deliberately included only in libalefrt.so, not libalefrt.a: Alef's static
 * libc has its own atexit implementation and does not provide __cxa_atexit.
 */
#include <stddef.h>

extern int __cxa_atexit(void (*)(void *), void *, void *);

int
atexit(void (*f)(void))
{
	return __cxa_atexit((void (*)(void *))f, NULL, NULL);
}
