/*
 * libalef on RISC-V: no timer interrupt here, so nothing preempts; the
 * critical section (rt.h) only counts.
 */
#include "../rt.h"

void
__alef_csenter(void)
{
	__alef_csdepth++;
}

void
__alef_csleave(void)
{
	if(--__alef_csdepth == 0 && __alef_pending)
		__alef_pendrun();
}

int
__alef_timerinit(void)
{
	return 0;
}

void
__alef_eint(void)
{
}
