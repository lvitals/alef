/*
 * libalef, portable: memmove, which the compiler calls for the copies
 * an aggregate assignment or a zerox makes.
 */
#include "rt.h"

void*
memmove(void *dst, void *src, size_t n)
{
	char *d = dst, *s = src;

	if(d < s)
		while(n-- > 0)
			*d++ = *s++;
	else if(d > s) {
		d += n;
		s += n;
		while(n-- > 0)
			*--d = *--s;
	}
	return dst;
}
