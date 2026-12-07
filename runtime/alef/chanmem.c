/*
 * libalef, portable: send and receive of aggregates, by address.
 */
#include "rt.h"

void*
ALEF_sndmem(AlefChan *c, void *v, int size, int sig)
{
	__alef_send(c, v, size, sig);
	return v;
}

void*
ALEF_rcvmem(AlefChan *c, void *dst, int size, int sig)
{
	__alef_recv(c, dst, size, sig);
	return dst;
}
