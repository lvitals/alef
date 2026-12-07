/*
 * <alef.h> synchronisation adts across procs (OS threads) and across the
 * tasks of one proc (cooperative): Lock, QLock, RWlock, Ref.
 */
#include <alef.h>

enum
{
	Nproc	= 4,
	Niter	= 20000,
	Ntask	= 3,
};

Lock	lk;
QLock	ql;
RWlock	rw;
Ref	ref;
int	counter, qcounter, shared;

void
worker(chan(int) done)
{
	int i;

	for(i = 0; i < Niter; i++){
		lk.lock();
		counter++;
		lk.unlock();
		ref.inc();
		if(i % 1000 == 0){
			rw.Wlock();
			shared++;
			rw.Wunlock();
		}else{
			rw.Rlock();
			if(shared < 0)
				print("bad shared\n");
			rw.Runlock();
		}
	}
	done <-= 1;
}

/* A task holds the QLock across a yield: the other tasks must wait
 * without blocking the OS thread (which would deadlock). */
void
qtask(chan(int) done)
{
	int i, v;

	for(i = 0; i < 5; i++){
		ql.lock();
		v = qcounter;
		<-done;			/* hand the thread to another task */
		qcounter = v + 1;
		ql.unlock();
	}
}

void
main(void)
{
	chan(int) done, tick;
	int i;

	alloc done, tick;
	for(i = 0; i < Nproc; i++)
		proc worker(done);
	for(i = 0; i < Nproc; i++)
		<-done;
	print("counter %d ref %d shared %d\n", counter, ref.ref(), shared);

	alloc tick;
	for(i = 0; i < Ntask; i++)
		task qtask(tick);
	for(i = 0; i < Ntask*5; i++)
		tick <-= 1;
	print("qcounter %d canlock %d\n", qcounter, ql.canlock());
	ql.unlock();
	print("dec %d\n", ref.dec());
}
