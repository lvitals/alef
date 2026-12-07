/*
 * <alef.h>'s synchronisation adts Lock and QLock (Alef methods compile
 * to Adt_method symbols: `l.lock()` calls Lock_lock(&l)). RWlock and Ref
 * are plain Alef built on these (libalef/std/rwlock.l, ref.l).
 *
 * Both must work between procs (OS threads) AND between tasks sharing
 * one OS thread: a task that finds the lock taken yields to the other
 * tasks of its thread (alef_taskyield()), since blocking the thread
 * would deadlock the task that holds it. A thread without tasks yields
 * the CPU instead.
 *
 * Layouts match <alef.h>:
 *	adt Lock  { int val; ... };
 *	adt QLock { Lock use; int used; void *queue; ... };
 * Lock is a test-and-set spin lock meant for short critical sections;
 * QLock is the one to hold across long operations.
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <pthread.h>
#include <sched.h>
#include <time.h>

typedef struct ALock ALock;
struct ALock
{
	int	val;
};

typedef struct AQLock AQLock;
struct AQLock
{
	ALock	use;
	int	used;
	void	*queue;
};

int	alef_taskactive(void);
int	alef_taskyield(void);

static void
backoff(int spins)
{
	struct timespec ts;

	/* another task of this thread may hold it: let it run */
	if(alef_taskactive() && alef_taskyield())
		return;
	if(spins < 64) {
		sched_yield();
		return;
	}
	ts.tv_sec = 0;
	ts.tv_nsec = 100*1000;	/* long wait: stop burning the CPU */
	nanosleep(&ts, 0);
}

int
Lock_canlock(ALock *l)
{
	return __atomic_exchange_n(&l->val, 1, __ATOMIC_ACQUIRE) == 0;
}

void
Lock_lock(ALock *l)
{
	int spins;

	for(spins = 0; !Lock_canlock(l); spins++)
		backoff(spins);
}

void
Lock_unlock(ALock *l)
{
	__atomic_store_n(&l->val, 0, __ATOMIC_RELEASE);
}

int
QLock_canlock(AQLock *q)
{
	int ok;

	Lock_lock(&q->use);
	ok = !q->used;
	if(ok)
		q->used = 1;
	Lock_unlock(&q->use);
	return ok;
}

void
QLock_lock(AQLock *q)
{
	int spins;

	for(spins = 0; !QLock_canlock(q); spins++)
		backoff(spins);
}

void
QLock_unlock(AQLock *q)
{
	Lock_lock(&q->use);
	q->used = 0;
	Lock_unlock(&q->use);
}

/*
 * Rendez (the reference manual: with QLock.lock, the library call that
 * can switch tasks): a place to sleep until woken, guarded by the
 * QLock r->l the caller holds around both calls, as in Plan 9. sleep
 * puts the caller on r's queue, releases r->l, waits, and takes r->l
 * back; wakeup wakes the first sleeper (1 if there was one), wakeupall
 * every one (how many). A task sleeping parks, so the other tasks of
 * its thread run on; a plain thread waits on its own condvar. A
 * wake-up that lands between releasing r->l and waiting is kept in
 * `fired`, never lost.
 */
typedef struct RWaiter RWaiter;
struct RWaiter
{
	RWaiter		*next;
	pthread_mutex_t	m;
	pthread_cond_t	cv;
	int		fired;
	void		*task;
};

typedef struct ARendez ARendez;
struct ARendez
{
	AQLock	*l;
	RWaiter	*head;
	RWaiter	*tail;
};

void*	alef_taskself(void);
void	alef_taskwake(void*);
void	alef_taskpark(void);

void
Rendez_sleep(ARendez *r)
{
	RWaiter w;
	int fired;

	pthread_mutex_init(&w.m, 0);
	pthread_cond_init(&w.cv, 0);
	w.fired = 0;
	w.task = alef_taskactive() ? alef_taskself() : 0;
	w.next = 0;
	if(r->tail)
		r->tail->next = &w;
	else
		r->head = &w;
	r->tail = &w;
	QLock_unlock(r->l);
	pthread_mutex_lock(&w.m);
	if(w.task != 0)
		for(;;) {
			fired = w.fired;
			pthread_mutex_unlock(&w.m);
			if(fired)
				break;
			alef_taskpark();
			pthread_mutex_lock(&w.m);
		}
	else {
		while(!w.fired)
			pthread_cond_wait(&w.cv, &w.m);
		pthread_mutex_unlock(&w.m);
	}
	pthread_cond_destroy(&w.cv);
	pthread_mutex_destroy(&w.m);
	QLock_lock(r->l);
}

int
Rendez_wakeup(ARendez *r)
{
	RWaiter *w;
	void *t;

	w = r->head;
	if(w == 0)
		return 0;
	r->head = w->next;
	if(r->head == 0)
		r->tail = 0;
	t = w->task;
	pthread_mutex_lock(&w->m);
	w->fired = 1;
	if(t == 0)
		pthread_cond_signal(&w->cv);
	pthread_mutex_unlock(&w->m);	/* w may be gone from here on */
	if(t != 0)
		alef_taskwake(t);
	return 1;
}

int
Rendez_wakeupall(ARendez *r)
{
	int n;

	for(n = 0; Rendez_wakeup(r); n++)
		;
	return n;
}
