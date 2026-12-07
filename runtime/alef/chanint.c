/*
 * libalef, portable: send and receive of int, short and char.
 */
#include "rt.h"

int
ALEF_sndint(AlefChan *c, int v, int sig)
{
	__alef_send(c, &v, sizeof v, sig);
	return v;
}

int
ALEF_rcvint(AlefChan *c, int sig)
{
	int v = 0;

	__alef_recv(c, &v, sizeof v, sig);
	return v;
}

short
ALEF_sndsint(AlefChan *c, short v, int sig)
{
	__alef_send(c, &v, sizeof v, sig);
	return v;
}

short
ALEF_rcvsint(AlefChan *c, int sig)
{
	short v = 0;

	__alef_recv(c, &v, sizeof v, sig);
	return v;
}

int
ALEF_sndchar(AlefChan *c, int v, int sig)
{
	unsigned char b = v;

	__alef_send(c, &b, 1, sig);
	return v;
}

int
ALEF_rcvchar(AlefChan *c, int sig)
{
	unsigned char b = 0;

	__alef_recv(c, &b, 1, sig);
	return b;
}
