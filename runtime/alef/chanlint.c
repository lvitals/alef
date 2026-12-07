/*
 * libalef, portable: send and receive of long long (Alef's lint, and
 * pointers and channels, which the compiler passes widened).
 */
#include "rt.h"

long long
ALEF_sndlint(AlefChan *c, long long v, int sig)
{
	__alef_send(c, &v, sizeof v, sig);
	return v;
}

long long
ALEF_rcvlint(AlefChan *c, int sig)
{
	long long v = 0;

	__alef_recv(c, &v, sizeof v, sig);
	return v;
}
