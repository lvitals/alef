/* expect: 31 */
/* Conversions: a 16-bit unsigned fits a 32-bit long, so long wins;
 * long long holds every unsigned long. */
int
main(void)
{
	unsigned u = 65535;
	long l = -1;
	unsigned long ul = 4294967295UL;
	long long ll = -1;
	int r = 0;

	if(l < u)			/* u converts to long: -1 < 65535 */
		r |= 1;
	if(ll < ul)			/* ul converts to long long */
		r |= 2;
	if((long)(u + 1u) == 0)		/* unsigned int arithmetic wraps at 16 bits */
		r |= 4;
	if(u + 1L == 65536L)		/* long arithmetic does not */
		r |= 8;
	if((unsigned long)l == ul)
		r |= 16;
	return r;
}
