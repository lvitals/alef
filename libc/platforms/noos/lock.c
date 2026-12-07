/*
 * The library's internal locks and stdio's FILE locks where there is no
 * operating system: there is one thread, so nothing to wait for; but
 * the platform's timer may preempt the runtime's tasks (libalef), so a
 * lock is its critical section, in which no preemption comes.
 */
#include "stdio_impl.h"
#include "lock.h"

void __alef_csenter(void);
void __alef_csleave(void);

void __lock(volatile int *l)
{
	__alef_csenter();
}

void __unlock(volatile int *l)
{
	__alef_csleave();
}

int __lockfile(FILE *f)
{
	__alef_csenter();
	return 1;
}

void __unlockfile(FILE *f)
{
	__alef_csleave();
}
