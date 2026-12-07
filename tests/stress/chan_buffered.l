/*
 * Stress: asynchronous channels at both extremes - capacity 1, where
 * the queue is always full or empty, and capacity 16 - each shared by
 * many producers and consumers (chan.c's buffered FIFO).
 */
#include <alef.h>

enum { NPROD = 6, NCONS = 6, PER = 3000 };

void
producer(chan(int)[1] c1, chan(int)[16] c16, chan(int) done)
{
	int i;

	for(i = 1; i <= PER; i++) {
		c1 <-= i;
		c16 <-= i;
	}
	done <-= 1;
}

void
consumer(chan(int)[1] c1, chan(int)[16] c16, int n, chan(lint) res)
{
	int i;
	lint sum;

	sum = 0;
	for(i = 0; i < n; i++) {
		sum += <-c1;
		sum += <-c16;
	}
	res <-= sum;
}

void
main(void)
{
	chan(int)[1] c1;
	chan(int)[16] c16;
	chan(int) done;
	chan(lint) res;
	int i;
	lint tot, want;

	alloc c1, c16, done, res;
	for(i = 0; i < NCONS; i++)
		proc consumer(c1, c16, NPROD*PER/NCONS, res);
	for(i = 0; i < NPROD; i++)
		proc producer(c1, c16, done);
	for(i = 0; i < NPROD; i++)
		<-done;
	tot = 0;
	for(i = 0; i < NCONS; i++)
		tot += <-res;
	want = 2*(lint)NPROD*PER*(PER+1)/2;
	print("sum ok %d\n", tot == want);
}
