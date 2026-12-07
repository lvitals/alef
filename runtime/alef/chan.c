/*
 * libalef, portable: channels - creation, the queues of waiting
 * senders and receivers, and the untyped transfer every typed send and
 * receive (chanint.c, chanlint.c, chanflt.c, chanmem.c) and alt use.
 */
#include "rt.h"


/* the entry points (at the end) */
AlefChan*	ALEF_chana(int nbuf, int size);
AlefChan*	ALEF_chanva(int nbuf, int size);
void	ALEF_chanu(AlefChan *c);
int	__alef_trysend(AlefChan *c, void *val, int size, int sig);
int	__alef_tryrecv(AlefChan *c, void *dst, int size, int sig);
void	__alef_send(AlefChan *c, void *val, int size, int sig);
void	__alef_recv(AlefChan *c, void *dst, int size, int sig);
int	ALEF_csnd(AlefChan *c);
int	ALEF_crcv(AlefChan *c);

static AlefChan*
newchan(int nbuf, int size)
{
	AlefChan *c;

	__alef_self();
	c = __alef_alloc(sizeof(AlefChan));
	c->nbuf = nbuf > 0 ? nbuf : 0;
	c->size = size;
	if(c->nbuf)
		c->buf = __alef_alloc(c->nbuf * size);
	return c;
}

static AlefChan*
ALEF_chana0(int nbuf, int size)
{
	return newchan(nbuf, size);
}

static AlefChan*
ALEF_chanva0(int nbuf, int size)
{
	AlefChan *c;

	c = newchan(nbuf, size);
	c->variant = 1;
	if(c->nbuf)
		c->bsig = __alef_alloc(c->nbuf * sizeof(int));
	return c;
}

static void
ALEF_chanu0(AlefChan *c)
{
	if(c == 0)
		return;
	free(c->buf);
	free(c->bsig);
	free(c);
}

/* the element type of the channel's first operation binds it */
void
__alef_chantype(AlefChan *c, int sig)
{
	if(c->variant)
		return;
	if(!c->typed) {
		c->sig = sig;
		c->typed = 1;
	} else if(c->sig != sig)
		__alef_fatal("channel element type mismatch");
}

/* a waiter that can take part: its alt has not fired, and on a variant
 * channel it carries the same element type (sig < 0: any) */
static int
live(AlefChan *c, Waiter *w, int sig)
{
	return (w->alt == 0 || w->alt->fired < 0) && (!c->variant || sig < 0 || w->sig == sig);
}

/* the first live waiter, taken off the queue; fired alts are dropped */
static Waiter*
takewaiter(AlefChan *c, Waiter **q, int sig)
{
	Waiter **p, *w;

	p = q;
	while((w = *p) != 0) {
		if(w->alt != 0 && w->alt->fired >= 0) {
			*p = w->next;
			continue;
		}
		if(live(c, w, sig)) {
			*p = w->next;
			return w;
		}
		p = &w->next;
	}
	return 0;
}

static void
complete(Waiter *w)
{
	if(w->alt)
		w->alt->fired = w->caseno;
	__alef_ready(w->task);
}

void
__alef_enqueue(Waiter **q, Waiter *w)
{
	Waiter **p;

	w->next = 0;
	for(p = q; *p; p = &(*p)->next)
		;
	*p = w;
}

void
__alef_unqueue(Waiter **q, Waiter *w)
{
	Waiter **p;

	for(p = q; *p; p = &(*p)->next)
		if(*p == w) {
			*p = w->next;
			return;
		}
}

/* sig < 0: any element type (the ? operators) */
int
__alef_cansend(AlefChan *c, int sig)
{
	Waiter *w;

	for(w = c->recvq; w; w = w->next)
		if(live(c, w, sig))
			return 1;
	return c->count < c->nbuf;
}

int
__alef_canrecv(AlefChan *c, int sig)
{
	Waiter *w;

	if(c->count > 0)
		return !c->variant || sig < 0 || c->bsig[c->head] == sig;
	for(w = c->sendq; w; w = w->next)
		if(live(c, w, sig))
			return 1;
	return 0;
}

/* into the buffer's free slot: at most an element's size */
static void
bufput(AlefChan *c, void *val, int size, int sig)
{
	int slot;

	slot = (c->head + c->count) % c->nbuf;
	__alef_copy(c->buf + slot * c->size, val, __alef_min(size, c->size));
	if(c->bsig)
		c->bsig[slot] = sig;
	c->count++;
}

/* send without blocking, when the channel can take it; a transfer
 * copies the smaller of the two sides (a pointer sent as a long long
 * into a pointer-sized destination) */
static int
__alef_trysend0(AlefChan *c, void *val, int size, int sig)
{
	Waiter *w;

	if((w = takewaiter(c, &c->recvq, sig)) != 0) {
		if(w->ptr)
			__alef_copy(w->ptr, val, __alef_min(size, w->size));
		complete(w);
		return 1;
	}
	if(c->count < c->nbuf) {
		bufput(c, val, size, sig);
		return 1;
	}
	return 0;
}

static int
__alef_tryrecv0(AlefChan *c, void *dst, int size, int sig)
{
	Waiter *w;

	if(c->count > 0) {
		if(c->variant && c->bsig[c->head] != sig)
			return 0;
		if(dst)
			__alef_copy(dst, c->buf + c->head * c->size, __alef_min(size, c->size));
		c->head = (c->head + 1) % c->nbuf;
		c->count--;
		/* a blocked sender's value takes the freed place */
		if((w = takewaiter(c, &c->sendq, c->variant ? -1 : sig)) != 0) {
			bufput(c, w->ptr, w->size, w->sig);
			complete(w);
		}
		return 1;
	}
	if((w = takewaiter(c, &c->sendq, sig)) != 0) {
		if(dst)
			__alef_copy(dst, w->ptr, __alef_min(size, w->size));
		complete(w);
		return 1;
	}
	return 0;
}

static void
__alef_send0(AlefChan *c, void *val, int size, int sig)
{
	Waiter w;

	if(c == 0)
		__alef_fatal("send on a nil channel");
	__alef_chantype(c, sig);
	if(__alef_trysend(c, val, size, sig))
		return;
	__alef_zero(&w, sizeof w);
	w.task = __alef_self();
	w.ptr = val;
	w.size = size;
	w.sig = sig;
	__alef_enqueue(&c->sendq, &w);
	__alef_block();
}

static void
__alef_recv0(AlefChan *c, void *dst, int size, int sig)
{
	Waiter w;

	if(c == 0)
		__alef_fatal("receive on a nil channel");
	__alef_chantype(c, sig);
	if(__alef_tryrecv(c, dst, size, sig))
		return;
	__alef_zero(&w, sizeof w);
	w.task = __alef_self();
	w.ptr = dst;
	w.size = size;
	w.sig = sig;
	__alef_enqueue(&c->recvq, &w);
	__alef_block();
}

static int
ALEF_csnd0(AlefChan *c)
{
	return c != 0 && __alef_cansend(c, -1);
}

static int
ALEF_crcv0(AlefChan *c)
{
	return c != 0 && __alef_canrecv(c, -1);
}

/* the entry points, each inside the runtime's critical section (rt.h) */

AlefChan*
ALEF_chana(int nbuf, int size)
{
	AlefChan* res;

	__alef_csenter();
	res = ALEF_chana0(nbuf, size);
	__alef_csleave();
	return res;
}

AlefChan*
ALEF_chanva(int nbuf, int size)
{
	AlefChan* res;

	__alef_csenter();
	res = ALEF_chanva0(nbuf, size);
	__alef_csleave();
	return res;
}

void
ALEF_chanu(AlefChan *c)
{
	__alef_csenter();
	ALEF_chanu0(c);
	__alef_csleave();
}

int
__alef_trysend(AlefChan *c, void *val, int size, int sig)
{
	int res;

	__alef_csenter();
	res = __alef_trysend0(c, val, size, sig);
	__alef_csleave();
	return res;
}

int
__alef_tryrecv(AlefChan *c, void *dst, int size, int sig)
{
	int res;

	__alef_csenter();
	res = __alef_tryrecv0(c, dst, size, sig);
	__alef_csleave();
	return res;
}

void
__alef_send(AlefChan *c, void *val, int size, int sig)
{
	__alef_csenter();
	__alef_send0(c, val, size, sig);
	__alef_csleave();
}

void
__alef_recv(AlefChan *c, void *dst, int size, int sig)
{
	__alef_csenter();
	__alef_recv0(c, dst, size, sig);
	__alef_csleave();
}

int
ALEF_csnd(AlefChan *c)
{
	int res;

	__alef_csenter();
	res = ALEF_csnd0(c);
	__alef_csleave();
	return res;
}

int
ALEF_crcv(AlefChan *c)
{
	int res;

	__alef_csenter();
	res = ALEF_crcv0(c);
	__alef_csleave();
	return res;
}
