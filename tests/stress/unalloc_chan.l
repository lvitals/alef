/*
 * Stress: a channel unallocated right after its last operation, over
 * and over, from both ends - the receiver frees it while the sender is
 * still waking inside the send (the use-after-free ALEF_chanu now
 * waits out), and the reverse.
 */
#include <alef.h>

enum { ROUNDS = 2000, NPAIR = 4 };

void
sendonce(chan(int) c, int v)
{
	c <-= v;
}

void
recvfree(chan(chan(int)) back, chan(int) c)
{
	<-c;
	back <-= c;
}

void
pair(chan(lint) res)
{
	chan(int) c;
	chan(chan(int)) back;
	int i;
	lint sum;

	alloc back;
	sum = 0;
	for(i = 1; i <= ROUNDS; i++) {
		/* receiver side frees: sender still inside its send */
		alloc c;
		proc sendonce(c, i);
		sum += <-c;
		unalloc c;

		/* sender side frees: another proc received it */
		alloc c;
		proc recvfree(back, c);
		c <-= i;
		c = <-back;
		unalloc c;
	}
	unalloc back;
	res <-= sum;
}

void
main(void)
{
	chan(lint) res;
	int i;
	lint tot;

	alloc res;
	for(i = 0; i < NPAIR; i++)
		proc pair(res);
	tot = 0;
	for(i = 0; i < NPAIR; i++)
		tot += <-res;
	print("sum ok %d\n", tot == (lint)NPAIR*ROUNDS*(ROUNDS+1)/2);
}
