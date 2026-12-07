/*
 * Stress: one synchronous channel shared by many senders and many
 * receivers at once (the rendezvous path of chan.c: hasdata/taken).
 * Every value must arrive exactly once: the sum and the count prove it.
 */
#include <alef.h>

enum { NSEND = 8, NRECV = 4, PER = 2000 };

void
sender(chan(int) c, int id, chan(int) done)
{
	int i;

	for(i = 0; i < PER; i++)
		c <-= id*PER + i + 1;
	done <-= 1;
}

void
receiver(chan(int) c, chan(tuple(int, lint)) res)
{
	int v, n;
	lint sum;

	n = 0;
	sum = 0;
	for(;;) {
		v = <-c;
		if(v == 0)		/* main's end marker */
			break;
		n++;
		sum += v;
	}
	res <-= (n, sum);
}

void
main(void)
{
	chan(int) c, done;
	chan(tuple(int, lint)) res;
	int i, n, tn;
	lint sum, tsum, want;

	alloc c, done, res;
	for(i = 0; i < NRECV; i++)
		proc receiver(c, res);
	for(i = 0; i < NSEND; i++)
		proc sender(c, i, done);
	for(i = 0; i < NSEND; i++)
		<-done;
	for(i = 0; i < NRECV; i++)
		c <-= 0;
	tn = 0;
	tsum = 0;
	for(i = 0; i < NRECV; i++) {
		(n, sum) = <-res;
		tn += n;
		tsum += sum;
	}
	want = (lint)NSEND*PER*(NSEND*PER+1)/2;
	print("count %d sum ok %d\n", tn, tsum == want);
}
