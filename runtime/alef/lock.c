/*
 * libalef, portable: locks and guarded blocks (!{ }).
 */
#include "rt.h"


typedef struct Lock Lock;
struct Lock
{
	int	held;
	Waiter	*q;
};

typedef struct AlefLock AlefLock;
struct AlefLock
{
	unsigned char	_m[40];
};

typedef struct AlefGuard AlefGuard;
struct AlefGuard
{
	int		inited;
	AlefLock	l;
};

/* the entry points (at the end) */
void	ALEF_lockinit(AlefLock *l);
void	ALEF_lock(AlefLock *l);
void	ALEF_unlock(AlefLock *l);
void	ALEF_guardenter(AlefGuard *g);
void	ALEF_guardleave(AlefGuard *g);

static void
lockacq(Lock *l)
{
	Waiter w;

	while(l->held) {
		__alef_zero(&w, sizeof w);
		w.task = __alef_self();
		__alef_enqueue(&l->q, &w);
		__alef_block();
	}
	l->held = 1;
}

static void
lockrel(Lock *l)
{
	Waiter *w;

	l->held = 0;
	if((w = l->q) != 0) {
		l->q = w->next;
		__alef_ready(w->task);
	}
}

static void
ALEF_lockinit0(AlefLock *l)
{
	__alef_zero(l, sizeof *l);
}

static void
ALEF_lock0(AlefLock *l)
{
	lockacq((Lock*)l);
}

static void
ALEF_unlock0(AlefLock *l)
{
	lockrel((Lock*)l);
}

static void
ALEF_guardenter0(AlefGuard *g)
{
	if(!g->inited) {
		__alef_zero(&g->l, sizeof g->l);
		g->inited = 1;
	}
	lockacq((Lock*)&g->l);
}

static void
ALEF_guardleave0(AlefGuard *g)
{
	lockrel((Lock*)&g->l);
}

/* the entry points, each inside the runtime's critical section (rt.h) */

void
ALEF_lockinit(AlefLock *l)
{
	__alef_csenter();
	ALEF_lockinit0(l);
	__alef_csleave();
}

void
ALEF_lock(AlefLock *l)
{
	__alef_csenter();
	ALEF_lock0(l);
	__alef_csleave();
}

void
ALEF_unlock(AlefLock *l)
{
	__alef_csenter();
	ALEF_unlock0(l);
	__alef_csleave();
}

void
ALEF_guardenter(AlefGuard *g)
{
	__alef_csenter();
	ALEF_guardenter0(g);
	__alef_csleave();
}

void
ALEF_guardleave(AlefGuard *g)
{
	__alef_csenter();
	ALEF_guardleave0(g);
	__alef_csleave();
}
