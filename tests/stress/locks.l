/*
 * Stress: every lock of <alef.h> under many procs - QLock and Lock
 * guarding a read-modify-write, Ref counted up and down, RWlock with
 * concurrent readers checking a writer's invariant (a == b) - and
 * canlock racing against lock.
 */
#include <alef.h>

enum { NPROC = 8, PER = 3000 };

QLock	q;
Lock	l;
Ref	r;
RWlock	rw;
int	qn, ln, a, b, torn, cangot;

void
worker(int id, chan(int) done)
{
	int i, t;

	for(i = 0; i < PER; i++) {
		q.lock();
		t = qn;
		qn = t + 1;
		q.unlock();

		l.lock();
		t = ln;
		ln = t + 1;
		l.unlock();

		r.inc();
		r.dec();

		if(id & 1) {
			rw.Wlock();
			a++;
			b++;
			rw.Wunlock();
		} else {
			rw.Rlock();
			if(a != b)
				torn++;		/* only readers here: never written concurrently */
			rw.Runlock();
		}

		if(q.canlock()) {
			cangot++;		/* protected by q itself */
			q.unlock();
		}
	}
	done <-= 1;
}

void
main(void)
{
	chan(int) done;
	int i;

	alloc done;
	for(i = 0; i < NPROC; i++)
		proc worker(i, done);
	for(i = 0; i < NPROC; i++)
		<-done;
	print("qlock %d lock %d ref %d rw %d torn %d canlock>0 %d\n",
		qn, ln, r.ref(), a, torn, cangot > 0);
}
