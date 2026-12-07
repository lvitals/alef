/*
 * libalef, portable: send and receive of float.
 */
#include "rt.h"

double
ALEF_sndflt(AlefChan *c, double v, int sig)
{
	__alef_send(c, &v, sizeof v, sig);
	return v;
}

double
ALEF_rcvflt(AlefChan *c, int sig)
{
	double v = 0;

	__alef_recv(c, &v, sizeof v, sig);
	return v;
}
