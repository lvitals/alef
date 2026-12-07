/*
 * libalef locks for guarded blocks (`!{ … }`).
 * A dedicated AlefGuard per static site; ALEF_lock/ALEF_unlock wrap a
 * pthread mutex. Also used if user code calls through QLock methods
 * once those are bound to these entry points.
 */
#include <u.h>
#include <libc.h>
#include <pthread.h>
#include "alefrt.h"

static pthread_mutex_t	guardinit = PTHREAD_MUTEX_INITIALIZER;

void
ALEF_lockinit(AlefLock *l)
{
	pthread_mutex_t *m;

	m = (pthread_mutex_t*)(void*)l->_m;
	pthread_mutex_init(m, 0);
}

void
ALEF_lock(AlefLock *l)
{
	pthread_mutex_lock((pthread_mutex_t*)(void*)l->_m);
}

void
ALEF_unlock(AlefLock *l)
{
	pthread_mutex_unlock((pthread_mutex_t*)(void*)l->_m);
}

/*
 * A site's lock is set up on first entry, exactly once: two threads
 * reaching a fresh site together must not both initialise the mutex
 * (one of them could already hold it).
 */
void
ALEF_guardenter(AlefGuard *g)
{
	if(!__atomic_load_n(&g->inited, __ATOMIC_ACQUIRE)) {
		pthread_mutex_lock(&guardinit);
		if(!g->inited) {
			ALEF_lockinit(&g->l);
			__atomic_store_n(&g->inited, 1, __ATOMIC_RELEASE);
		}
		pthread_mutex_unlock(&guardinit);
	}
	ALEF_lock(&g->l);
}

void
ALEF_guardleave(AlefGuard *g)
{
	ALEF_unlock(&g->l);
}
