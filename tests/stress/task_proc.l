/*
 * Stress: tasks and procs mixed - several procs, each running several
 * tasks, all sending to one channel that tasks of yet another proc
 * receive from (task.c's cooperative scheduler inside chan.c's waits).
 */
#include <alef.h>

enum { NPROC = 4, NTASK = 4, PER = 500 };

void
sendtask(chan(int) c, chan(int) done)
{
	int i;

	for(i = 1; i <= PER; i++)
		c <-= i;
	done <-= 1;
}

void
host(chan(int) c, chan(int) done)
{
	int i;

	for(i = 0; i < NTASK; i++)
		task sendtask(c, done);
}

void
recvtask(chan(int) c, int n, chan(lint) res)
{
	int i;
	lint sum;

	sum = 0;
	for(i = 0; i < n; i++)
		sum += <-c;
	res <-= sum;
}

void
sink(chan(int) c, chan(lint) res)
{
	int i;

	for(i = 0; i < 2; i++)
		task recvtask(c, NPROC*NTASK*PER/2, res);
}

void
main(void)
{
	chan(int) c, done;
	chan(lint) res;
	int i;
	lint tot;

	alloc c, done, res;
	proc sink(c, res);
	for(i = 0; i < NPROC; i++)
		proc host(c, done);
	for(i = 0; i < NPROC*NTASK; i++)
		<-done;
	tot = <-res;
	tot += <-res;
	print("sum ok %d\n", tot == (lint)NPROC*NTASK*PER*(PER+1)/2);
}
