/*
 * libalef `alt`. See alefrt.h's ALEF_doselect doc comment for the
 * contract; see chan.c's alef_trysend()/alef_tryrecv() (internal,
 * hence redeclared `extern` below rather than exposed in alefrt.h)
 * for what "ready" means per case.
 *
 * Algorithm: try every case in a fresh random order (so that, per
 * users_guide.md, "when more than one channel is ready, a case
 * associated with a ready channel is selected at random" - not just
 * "the first ready one in source order" every time); if none succeeds,
 * sleep until one of the alt's own channels changes, then try again.
 * The alt is linked on each of its channels (chanint.h) and woken by
 * that channel alone - no timeout, and no wake-up for changes on
 * channels it isn't selecting on. Inside a task, the alt parks instead,
 * and the other tasks of its thread run meanwhile (task.c).
 */
#include <pthread.h>
#include <stdlib.h>
#include "alefrt.h"

#include "chanint.h"

/* Register (+1) or withdraw (-1) this alt as a receiver on the channels
 * of its receive cases, so another alt's send case can reach it. */
static void
altrecvs(AlefAltCase *cases, int ncase, int delta)
{
	int i;

	for(i = 0; i < ncase; i++)
		if(!cases[i].isSend)
			alef_altrecv(cases[i].chan, delta);
}

static void
shuffle(int *order, int n)
{
	int i, j, t;

	for(i = n-1; i > 0; i--) {
		j = rand() % (i+1);
		t = order[i];
		order[i] = order[j];
		order[j] = t;
	}
}

/* One pass over the cases in random order: the index taken, or -1. */
static int
tryall(AlefAltCase *cases, int ncase, int *order)
{
	int i, idx, ok;

	shuffle(order, ncase);
	for(i = 0; i < ncase; i++) {
		idx = order[i];
		if(cases[idx].isSend)
			ok = alef_trysend(cases[idx].chan, cases[idx].val, cases[idx].size,
				cases[idx].sig);
		else
			ok = alef_tryrecv(cases[idx].chan, cases[idx].dst, cases[idx].size,
				cases[idx].sig);
		if(ok)
			return idx;
	}
	return -1;
}

int
ALEF_doselect(AlefAltCase *cases, int ncase)
{
	int *order, i, idx;
	AltWait w;
	AltLink *links;

	order = malloc(ncase * sizeof(int));
	links = malloc(ncase * sizeof(AltLink));
	if(order == 0 || links == 0)
		abort();
	pthread_mutex_init(&w.m, 0);
	pthread_cond_init(&w.cv, 0);
	w.fired = 0;
	w.task = alef_taskactive() ? alef_taskself() : 0;
	for(i = 0; i < ncase; i++) {
		alef_chantype(cases[i].chan, cases[i].sig, cases[i].size);
		order[i] = i;
		links[i].w = &w;
		alef_altwatch(cases[i].chan, &links[i], 1);
	}
	altrecvs(cases, ncase, 1);

	for(;;) {
		/*
		 * Cleared before the pass, not after: a change landing
		 * between the pass and the sleep has already set it again,
		 * so the wait below cannot miss it.
		 */
		pthread_mutex_lock(&w.m);
		w.fired = 0;
		pthread_mutex_unlock(&w.m);
		if((idx = tryall(cases, ncase, order)) >= 0)
			break;
		if(w.task != 0) {	/* a task: park, the thread's others run */
			alef_taskpark();
			continue;
		}
		pthread_mutex_lock(&w.m);
		while(!w.fired)
			pthread_cond_wait(&w.cv, &w.m);
		pthread_mutex_unlock(&w.m);
	}

	altrecvs(cases, ncase, -1);
	for(i = 0; i < ncase; i++)
		alef_altwatch(cases[i].chan, &links[i], 0);
	pthread_cond_destroy(&w.cv);
	pthread_mutex_destroy(&w.m);
	free(links);
	free(order);
	return idx;
}
