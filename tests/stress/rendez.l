/*
 * Stress: Rendez under contention - producer and consumer procs, and
 * producer tasks, around a small ring guarded by one QLock and two
 * Rendez, with wakeup and wakeupall both in play. A lost wake-up hangs
 * the run; a double one corrupts the count or the sum.
 */
#include <alef.h>

enum { NRING = 4, NPROD = 4, NTASK = 4, NCONS = 3, PER = 600 };

QLock	lk;
Rendez	nonempty, nonfull;
int	ring[NRING], head, count;

void
put(int v)
{
	lk.lock();
	while(count == NRING)
		nonfull.sleep();
	ring[(head + count) % NRING] = v;
	count++;
	nonempty.wakeup();
	lk.unlock();
}

int
get(void)
{
	int v;

	lk.lock();
	while(count == 0)
		nonempty.sleep();
	v = ring[head];
	head = (head + 1) % NRING;
	count--;
	if(count == 0)
		nonfull.wakeupall();	/* several producers may be asleep */
	else
		nonfull.wakeup();
	lk.unlock();
	return v;
}

void
producer(chan(int) done)
{
	int i;

	for(i = 1; i <= PER; i++)
		put(i);
	done <-= 1;
}

void
taskhost(chan(int) done)
{
	int i;

	for(i = 0; i < NTASK; i++)
		task producer(done);
}

void
consumer(int n, chan(lint) res)
{
	int i;
	lint sum;

	sum = 0;
	for(i = 0; i < n; i++)
		sum += get();
	res <-= sum;
}

void
main(void)
{
	chan(int) done;
	chan(lint) res;
	int i, total;
	lint sum;

	nonempty.l = &lk;
	nonfull.l = &lk;
	alloc done, res;
	total = (NPROD + NTASK) * PER;
	for(i = 0; i < NCONS - 1; i++)
		proc consumer(total / NCONS, res);
	proc consumer(total - (NCONS - 1) * (total / NCONS), res);
	for(i = 0; i < NPROD; i++)
		proc producer(done);
	proc taskhost(done);
	for(i = 0; i < NPROD + NTASK; i++)
		<-done;
	sum = 0;
	for(i = 0; i < NCONS; i++)
		sum += <-res;
	print("sum ok %d\n", sum == (lint)(NPROD + NTASK) * PER * (PER + 1) / 2);
}
