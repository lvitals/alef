/*
 * libalef, portable: alt - a ready case at random, else wait on every
 * case's channel until one completes.
 */
#include "rt.h"


/* the compiler's alt case: 40 bytes, eight-byte words (its lowering) */
typedef struct AlefAltCase AlefAltCase;
struct AlefAltCase
{
	long long	chan;
	int		isSend;
	char		pad1[8 - sizeof(int)];
	long long	val;
	long long	dst;
	int		size;
	char		pad2[4 - sizeof(int)];
	int		sig;
	char		pad3[4 - sizeof(int)];
};

static unsigned	seed = 1;

/* the entry points (at the end) */
int	ALEF_doselect(AlefAltCase *cases, int ncase);

/* constants that fit 16 bits: no wider arithmetic on any target */
static int
rnd(int n)
{
	seed = seed * 25173u + 13849u;
	return (int)((seed >> 4) % (unsigned)n);
}

static Waiter**
queue(Waiter *w)
{
	return w->send ? &w->chan->sendq : &w->chan->recvq;
}

/* Each case becomes a Waiter once (the compiler's 64-bit case words
 * read a single time, a pointer as their low bytes: every target here
 * is little-endian), and every pass walks them by pointer. */
static int
ALEF_doselect0(AlefAltCase *cases, int ncase)
{
	Waiter *ws, *w, *end;
	AlefAltCase *k;
	Alt alt;
	int i, nready;

	if(ncase <= 0)
		__alef_fatal("alt without cases");
	ws = __alef_alloc(ncase * sizeof(Waiter));
	end = ws + ncase;
	alt.fired = -1;
	for(w = ws, k = cases, i = 0; w < end; w++, k++, i++) {
		__alef_copy(&w->chan, &k->chan, sizeof w->chan);
		if(w->chan == 0)
			__alef_fatal("alt on a nil channel");
		w->send = k->isSend;
		__alef_copy(&w->ptr, w->send ? &k->val : &k->dst, sizeof w->ptr);
		w->size = k->size;
		w->sig = k->sig;
		w->caseno = i;
		w->task = __alef_self();
		w->alt = &alt;
		__alef_chantype(w->chan, w->sig);
	}
	/* a ready case at random, when there is one */
	nready = 0;
	for(w = ws; w < end; w++)
		if(w->send ? __alef_cansend(w->chan, w->sig) : __alef_canrecv(w->chan, w->sig))
			nready++;
	if(nready > 0) {
		w = ws + rnd(ncase);
		for(i = 0; i < ncase; i++) {
			if(w->send ? __alef_trysend(w->chan, w->ptr, w->size, w->sig) :
			   __alef_tryrecv(w->chan, w->ptr, w->size, w->sig)) {
				i = w->caseno;
				free(ws);
				return i;
			}
			if(++w == end)
				w = ws;
		}
	}
	/* none: wait on every case's channel until one completes */
	for(w = ws; w < end; w++)
		__alef_enqueue(queue(w), w);
	__alef_block();
	for(w = ws; w < end; w++)
		__alef_unqueue(queue(w), w);
	free(ws);
	return alt.fired;
}

/* the entry points, each inside the runtime's critical section (rt.h) */

int
ALEF_doselect(AlefAltCase *cases, int ncase)
{
	int res;

	__alef_csenter();
	res = ALEF_doselect0(cases, ncase);
	__alef_csleave();
	return res;
}
