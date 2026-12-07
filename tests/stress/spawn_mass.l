/*
 * Stress: thousands of short-lived procs and tasks created and ended
 * (proc.c's live count and alef_procend, task.c's zombie reaping), in
 * waves, from several procs at once.
 */
#include <alef.h>

enum { NSPAWNER = 4, WAVE = 250, NWAVE = 4 };

void
brief(chan(int) c, int v)
{
	c <-= v;
}

void
briefterm(chan(int) c, int v)
{
	c <-= v;
	terminate(nil);
}

void
spawner(chan(lint) res)
{
	chan(int) c;
	int w, i;
	lint sum;

	alloc c;
	sum = 0;
	for(w = 0; w < NWAVE; w++) {
		for(i = 1; i <= WAVE; i++)
			if(i & 1)
				proc brief(c, i);
			else
				proc briefterm(c, i);
		for(i = 0; i < WAVE; i++)
			sum += <-c;
		for(i = 1; i <= WAVE; i++)
			task brief(c, i);
		for(i = 0; i < WAVE; i++)
			sum += <-c;
	}
	res <-= sum;
}

void
main(void)
{
	chan(lint) res;
	int i;
	lint tot;

	alloc res;
	for(i = 0; i < NSPAWNER; i++)
		proc spawner(res);
	tot = 0;
	for(i = 0; i < NSPAWNER; i++)
		tot += <-res;
	print("sum ok %d\n", tot == (lint)NSPAWNER*NWAVE*2*WAVE*(WAVE+1)/2);
}
