/*
 * libalef, portable: <alef.h>'s synchronisation adts Lock, QLock and
 * Rendez (Alef methods compile to Adt_method symbols: `l.lock()` calls
 * Lock_lock(&l)). Every proc and task here is a coroutine, so a lock
 * is only ever contended across a switch: Lock yields until it is
 * free, QLock and Rendez queue their waiters.
 *
 * Layouts match <alef.h>:
 *	adt Lock   { int val; ... };
 *	adt QLock  { Lock use; int used; void *queue; ... };
 *	adt Rendez { QLock *l; void *head; void *tail; ... };
 */
#include "rt.h"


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
	Waiter	*queue;
};

typedef struct ARendez ARendez;
struct ARendez
{
	AQLock	*l;
	Waiter	*head;
	Waiter	*tail;
};

void	QLock_lock(AQLock*);
void	QLock_unlock(AQLock*);

/* the entry points (at the end) */
int	Lock_canlock(ALock *l);
void	Lock_lock(ALock *l);
void	Lock_unlock(ALock *l);
int	QLock_canlock(AQLock *q);
void	QLock_lock(AQLock *q);
void	QLock_unlock(AQLock *q);
void	Rendez_sleep(ARendez *r);
int	Rendez_wakeup(ARendez *r);
int	Rendez_wakeupall(ARendez *r);

static int
Lock_canlock0(ALock *l)
{
	if(l->val)
		return 0;
	l->val = 1;
	return 1;
}

static void
Lock_lock0(ALock *l)
{
	while(!Lock_canlock(l))
		if(!__alef_yield())
			__alef_fatal("deadlock: a Lock no other task can release");
}

static void
Lock_unlock0(ALock *l)
{
	l->val = 0;
}

static int
QLock_canlock0(AQLock *q)
{
	if(q->used)
		return 0;
	q->used = 1;
	return 1;
}

static void
QLock_lock0(AQLock *q)
{
	Waiter w;

	if(QLock_canlock(q))
		return;
	__alef_zero(&w, sizeof w);
	w.task = __alef_self();
	__alef_enqueue(&q->queue, &w);
	__alef_block();
	/* QLock_unlock handed it over: still used, now ours */
}

static void
QLock_unlock0(AQLock *q)
{
	Waiter *w;

	if((w = q->queue) != 0) {
		q->queue = w->next;
		__alef_ready(w->task);
		return;
	}
	q->used = 0;
}

static void
Rendez_sleep0(ARendez *r)
{
	Waiter w;

	__alef_zero(&w, sizeof w);
	w.task = __alef_self();
	if(r->tail)
		r->tail->next = &w;
	else
		r->head = &w;
	r->tail = &w;
	QLock_unlock(r->l);
	__alef_block();
	QLock_lock(r->l);
}

static int
Rendez_wakeup0(ARendez *r)
{
	Waiter *w;

	w = r->head;
	if(w == 0)
		return 0;
	r->head = w->next;
	if(r->head == 0)
		r->tail = 0;
	__alef_ready(w->task);
	return 1;
}

static int
Rendez_wakeupall0(ARendez *r)
{
	int n;

	for(n = 0; Rendez_wakeup(r); n++)
		;
	return n;
}

/* the entry points, each inside the runtime's critical section (rt.h) */

int
Lock_canlock(ALock *l)
{
	int res;

	__alef_csenter();
	res = Lock_canlock0(l);
	__alef_csleave();
	return res;
}

void
Lock_lock(ALock *l)
{
	__alef_csenter();
	Lock_lock0(l);
	__alef_csleave();
}

void
Lock_unlock(ALock *l)
{
	__alef_csenter();
	Lock_unlock0(l);
	__alef_csleave();
}

int
QLock_canlock(AQLock *q)
{
	int res;

	__alef_csenter();
	res = QLock_canlock0(q);
	__alef_csleave();
	return res;
}

void
QLock_lock(AQLock *q)
{
	__alef_csenter();
	QLock_lock0(q);
	__alef_csleave();
}

void
QLock_unlock(AQLock *q)
{
	__alef_csenter();
	QLock_unlock0(q);
	__alef_csleave();
}

void
Rendez_sleep(ARendez *r)
{
	__alef_csenter();
	Rendez_sleep0(r);
	__alef_csleave();
}

int
Rendez_wakeup(ARendez *r)
{
	int res;

	__alef_csenter();
	res = Rendez_wakeup0(r);
	__alef_csleave();
	return res;
}

int
Rendez_wakeupall(ARendez *r)
{
	int res;

	__alef_csenter();
	res = Rendez_wakeupall0(r);
	__alef_csleave();
	return res;
}
