/*
 * libalef channels: see include/compat/alefrt.h for the documented
 * channel models and run-time cross-unit element-type checking.
 *
 * Two independent models, chosen once at ALEF_chana() time by nbuf
 * (the `[N]` capacity users_guide.md's "asynchronous channel" syntax gives -
 * see type2.c's tyalloc(), which already passes the real n->t->nbuf
 * through; this file used to just ignore it, always behaving as
 * nbuf==0):
 *
 *  - nbuf == 0 (synchronous/rendezvous, the default with no `[N]`):
 *    at most one sender's value is ever "pending" on the channel at a
 *    time (`hasdata`); a second sender blocks until the first has been
 *    picked up by a receiver. `nsend`/`nrecv` count threads currently
 *    trying to rendezvous (used by ALEF_csnd/ALEF_crcv and by the
 *    non-blocking alef_trysend()/alef_tryrecv() alt.c uses - a
 *    receiver counts as "there" as soon as it starts waiting, before
 *    any sender shows up, so a send can hand off to it directly
 *    without going through the slower blocking dance in alef_send()).
 *  - nbuf > 0 (asynchronous/buffered): a real bounded FIFO queue of
 *    nbuf slots, each `size` bytes (`buf`/`head`/`count`) - users_guide.md's
 *    own documented semantics: a send succeeds immediately while
 *    count < nbuf (blocks only when full); a receive succeeds
 *    immediately while count > 0 (blocks only when empty). No
 *    per-value sender/receiver handshake is needed here (unlike the
 *    nbuf==0 case's dseq/tseq hand-off): the queue itself is the hand-off.
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 199309L	/* clock_gettime */
#endif
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "alefrt.h"
#include "chanint.h"

/* How long an alt's send offers a value to polling alts (alef_trysend):
 * a little over alt.c's own 2ms poll, so one poll round always sees it. */
enum { Offernsec = 3L*1000*1000 };

/* task.c: true once the calling OS thread has ever created a task
 * (see that file's header) - a plain proc/main thread that never
 * does keeps blocking for real below, unchanged; one that has must
 * yield instead, or it would starve its own sibling tasks. */

struct AlefChan
{
	pthread_mutex_t	m;
	pthread_cond_t	cv;
	int	nbuf;
	int	size;
	int	typesig;
	int	hastypesig;
	int	nsend;
	int	nrecv;
	void	*data;
	int	hasdata;
	/*
	 * The rendezvous hand-off, per value: a sender's deposit is number
	 * ++dseq; a receiver taking the pending value sets tseq to it. A
	 * sender waits until tseq reaches its own number. (A single
	 * `taken` flag shared by all senders lost hand-offs: another
	 * sender depositing before the first woke up reset it, and the
	 * first then waited for a value that was not its own while its
	 * receiver was already answering it.)
	 */
	unsigned long	dseq;
	unsigned long	tseq;
	/* Buffered (nbuf > 0) only - see this file's own header. A plain
	 * circular queue: buf holds nbuf*size bytes, head is the oldest
	 * occupied slot's index, count how many of the nbuf slots (0..nbuf)
	 * are occupied. */
	unsigned char	*buf;
	int	head;
	int	count;
	/* A variant protocol, chan(T1, T2, ...) (ALEF_chanva): each value
	 * travels with its type's signature - dsig for the one pending
	 * rendezvous value, bsig[] per buffered slot - and a receive
	 * (always an alt case, one per type) takes only its own type. */
	int	variant;
	int	dsig;
	int	*bsig;
	/* alts polling this channel with a receive case (alef_altrecv):
	 * an alt's send may offer them a value (alef_trysend) */
	int	naltrecv;
	AltLink	*alts;		/* alts sleeping until this channel changes */
};

static void	dropalt(AlefChan*, AltLink*);

/*
 * Wait for c to change (caller holds c->m, and re-checks its condition
 * after). A plain thread sleeps on c->cv; a task instead parks with a
 * link on c, so the other tasks of its thread keep running.
 */
static void
chanwait(AlefChan *c)
{
	AltWait w;
	AltLink l;

	if(!alef_taskactive()) {
		pthread_cond_wait(&c->cv, &c->m);
		return;
	}
	w.task = alef_taskself();
	l.w = &w;
	l.next = c->alts;
	c->alts = &l;
	pthread_mutex_unlock(&c->m);
	alef_taskpark();
	pthread_mutex_lock(&c->m);
	dropalt(c, &l);
}


/*
 * c's state changed (caller holds c->m): wake the blocked senders and
 * receivers waiting on c->cv, and every alt watching c.
 */
static void
changed(AlefChan *c)
{
	AltLink *l;

	pthread_cond_broadcast(&c->cv);
	for(l = c->alts; l != 0; l = l->next) {
		if(l->w->task != 0) {
			alef_taskwake(l->w->task);
			continue;
		}
		pthread_mutex_lock(&l->w->m);
		l->w->fired = 1;
		pthread_cond_signal(&l->w->cv);
		pthread_mutex_unlock(&l->w->m);
	}
}

/* Take link l off c (caller holds c->m). */
static void
dropalt(AlefChan *c, AltLink *l)
{
	AltLink **p;

	for(p = &c->alts; *p != 0; p = &(*p)->next)
		if(*p == l) {
			*p = l->next;
			break;
		}
}

/* ALEF_doselect: hang (on) or take down (off) one of its links on c */
void
alef_altwatch(AlefChan *c, AltLink *l, int on)
{
	pthread_mutex_lock(&c->m);
	if(on) {
		l->next = c->alts;
		c->alts = l;
	} else
		dropalt(c, l);
	pthread_mutex_unlock(&c->m);
}

AlefChan*
ALEF_chana(int nbuf, int size)
{
	AlefChan *c;

	c = malloc(sizeof(AlefChan));
	pthread_mutex_init(&c->m, 0);
	pthread_cond_init(&c->cv, 0);
	c->nbuf = nbuf;
	c->size = size;
	c->typesig = 0;
	c->hastypesig = 0;
	c->nsend = 0;
	c->nrecv = 0;
	c->data = 0;
	c->hasdata = 0;
	c->dseq = 0;
	c->tseq = 0;
	c->buf = nbuf > 0 ? malloc((size_t)nbuf * (size_t)size) : 0;
	c->head = 0;
	c->count = 0;
	c->variant = 0;
	c->dsig = 0;
	c->bsig = 0;
	c->naltrecv = 0;
	c->alts = 0;
	return c;
}

AlefChan*
ALEF_chanva(int nbuf, int size)
{
	AlefChan *c;

	c = ALEF_chana(nbuf, size);	/* size: the largest variant's */
	c->variant = 1;
	if(nbuf > 0)
		c->bsig = calloc((size_t)nbuf, sizeof(int));
	return c;
}

/* Bind the first operation's compiler-generated structural signature
 * to the channel. A separately compiled unit that declared the same
 * channel with a different element type then fails before any bytes
 * are copied with the wrong width or interpretation. */
void
alef_chantype(AlefChan *c, int sig, int size)
{
	pthread_mutex_lock(&c->m);
	if(c->variant) {		/* one signature per value instead */
		if(size > c->size) {
			fprintf(stderr, "libalef: variant channel element too large (%d, max %d)\n",
				size, c->size);
			abort();
		}
		pthread_mutex_unlock(&c->m);
		return;
	}
	if(size != c->size) {
		fprintf(stderr, "libalef: channel element size mismatch (%d, expected %d)\n",
			size, c->size);
		abort();
	}
	if(!c->hastypesig) {
		c->typesig = sig;
		c->hastypesig = 1;
	} else if(c->typesig != sig) {
		fprintf(stderr, "libalef: channel type signature mismatch (%08x, expected %08x)\n",
			(unsigned)sig, (unsigned)c->typesig);
		abort();
	}
	pthread_mutex_unlock(&c->m);
}

void
ALEF_chanu(AlefChan *c)
{
	if(c == 0)
		return;
	/*
	 * "unalloc on a channel first waits for pending operations on it
	 * to complete": a receiver that just got its value returns while
	 * the sender is still to wake inside alef_send() (and vice
	 * versa), and freeing now would pull the mutex out from under it.
	 */
	pthread_mutex_lock(&c->m);
	while(c->nsend > 0 || c->nrecv > 0)
		chanwait(c);
	pthread_mutex_unlock(&c->m);
	pthread_mutex_destroy(&c->m);
	pthread_cond_destroy(&c->cv);
	free(c->buf);
	free(c->bsig);
	free(c);
}

/* Buffered (nbuf > 0) helpers - caller holds c->m and has already
 * checked there's room (bufput) or data (bufget); see this file's
 * own header for the queue's shape. */
static void
bufput(AlefChan *c, void *valptr, int size, int sig)
{
	int tail;

	tail = (c->head + c->count) % c->nbuf;
	if(c->bsig)
		c->bsig[tail] = sig;
	memmove(c->buf + (size_t)tail * (size_t)c->size, valptr, (size_t)size);
	c->count++;
}

static void
bufget(AlefChan *c, void *dst, int size)
{
	if(dst)
		memmove(dst, c->buf + (size_t)c->head * (size_t)c->size, (size_t)size);
	c->head = (c->head + 1) % c->nbuf;
	c->count--;
}

void
alef_send(AlefChan *c, void *valptr, int size, int sig)
{
	unsigned long my;

	pthread_mutex_lock(&c->m);

	if(c->nbuf > 0) {
		/* Buffered: no per-value handshake with a specific receiver
		 * (unlike below) - the queue itself is the hand-off, so a
		 * send that finds room just deposits and returns. */
		c->nsend++;
		changed(c);
			while(c->count == c->nbuf)
			chanwait(c);
		bufput(c, valptr, size, sig);
		c->nsend--;
		changed(c);
		pthread_mutex_unlock(&c->m);
			return;
	}

	/*
	 * Only alef_recv()'s memmove() needs the element size - the
	 * sender just deposits a pointer. Kept as a parameter anyway,
	 * unused, for symmetry with alef_recv()/alef_tryrecv() (every
	 * caller - the SNDRCV macro below, ALEF_sndmem(), alt.c's
	 * AlefAltCase.size - already has the size in hand for the
	 * matching receive side of the same call).
	 */
	(void)size;
	c->nsend++;
	changed(c);
	while(c->hasdata)
		chanwait(c);
	c->data = valptr;
	c->dsig = sig;
	c->hasdata = 1;
	my = ++c->dseq;
	changed(c);
	while(c->tseq < my)
		chanwait(c);
	/* the receiver cleared hasdata; another sender may be pending now */
	c->nsend--;
	changed(c);
	pthread_mutex_unlock(&c->m);
}

void
alef_recv(AlefChan *c, void *dst, int size)
{
	pthread_mutex_lock(&c->m);

	if(c->nbuf > 0) {
		c->nrecv++;
		changed(c);
			while(c->count == 0)
			chanwait(c);
		bufget(c, dst, size);
		c->nrecv--;
		changed(c);
		pthread_mutex_unlock(&c->m);
			return;
	}

	c->nrecv++;
	changed(c);
	while(!c->hasdata)
		chanwait(c);
	if(dst)
		memmove(dst, c->data, size);
	c->tseq = c->dseq;	/* that sender's value is taken */
	/*
	 * The receiver clears hasdata, in the same critical section as
	 * the copy: by the time any other thread can look again, this
	 * hand-off is complete, and the next sender may deposit. (Leaving
	 * it to the sender let a second receive read the same value
	 * twice; the sender clearing it too erased the next sender's
	 * deposit whenever that one got in first.)
	 */
	c->hasdata = 0;
	c->nrecv--;
	changed(c);
	pthread_mutex_unlock(&c->m);
}

/* Non-blocking: succeeds only if a send/receive can complete
 * immediately - a counterpart already there (unbuffered) or the
 * queue has room/data (buffered). Used by ALEF_csnd/ALEF_crcv and by
 * alt.c's polling loop. */
int
alef_trysend(AlefChan *c, void *valptr, int size, int sig)
{
	unsigned long my;

	pthread_mutex_lock(&c->m);

	if(c->nbuf > 0) {
		if(c->count == c->nbuf) {
			pthread_mutex_unlock(&c->m);
			return 0;
		}
		bufput(c, valptr, size, sig);
		changed(c);
		pthread_mutex_unlock(&c->m);
			return 1;
	}

	(void)size; /* see alef_send()'s own note - same reasoning here */
	if(c->hasdata || (c->nrecv == 0 && c->naltrecv == 0)) {
		pthread_mutex_unlock(&c->m);
		return 0;
	}
	c->nsend++;	/* pending until taken: ALEF_chanu() waits for it */
	c->data = valptr;
	c->dsig = sig;
	c->hasdata = 1;
	my = ++c->dseq;
	changed(c);
	if(c->nrecv > 0) {
		/* a blocked receiver is committed: it will take it */
		while(c->tseq < my)
			chanwait(c);
	} else {
		/*
		 * Only alts are polling: offer the value for a moment, then
		 * withdraw it if nobody took it (an alt may pick another of
		 * its cases) - under c->m, so a receiver either got it or
		 * never will. A task first lets the ready tasks of its own
		 * thread run: a receiving alt among them can only take the
		 * value then, and waiting would block the thread it needs.
		 */
		struct timespec ts;
		int i;

		if(alef_taskactive()) {
			for(i = 0; i < 8 && c->tseq < my; i++) {
				pthread_mutex_unlock(&c->m);
				i = alef_taskyield() ? i : 8;
				pthread_mutex_lock(&c->m);
			}
		}
		clock_gettime(CLOCK_REALTIME, &ts);
		ts.tv_nsec += Offernsec;
		if(ts.tv_nsec >= 1000000000L) {
			ts.tv_sec++;
			ts.tv_nsec -= 1000000000L;
		}
		while(c->tseq < my && c->nrecv == 0)
			if(pthread_cond_timedwait(&c->cv, &c->m, &ts) != 0)
				break;
		while(c->tseq < my && c->nrecv > 0)	/* a real receiver arrived */
			chanwait(c);
	}
	if(c->tseq < my) {
		/* still pending, and still ours: nothing deposits over it */
		c->hasdata = 0;
		c->nsend--;
		changed(c);
		pthread_mutex_unlock(&c->m);
		return 0;
	}
	c->nsend--;
	changed(c);
	pthread_mutex_unlock(&c->m);
	return 1;
}

/* ALEF_doselect: an alt starts (+1) or stops (-1) polling c to receive */
void
alef_altrecv(AlefChan *c, int delta)
{
	pthread_mutex_lock(&c->m);
	c->naltrecv += delta;
	if(delta > 0)
		changed(c);	/* an alt's send may now offer to it */
	pthread_mutex_unlock(&c->m);
}

int
alef_tryrecv(AlefChan *c, void *dst, int size, int sig)
{
	pthread_mutex_lock(&c->m);

	if(c->nbuf > 0) {
		if(c->count == 0 || (c->variant && c->bsig[c->head] != sig)) {
			pthread_mutex_unlock(&c->m);
			return 0;
		}
		bufget(c, dst, size);
		changed(c);
		pthread_mutex_unlock(&c->m);
			return 1;
	}

	if(!c->hasdata || (c->variant && c->dsig != sig)) {
		pthread_mutex_unlock(&c->m);
		return 0;
	}
	if(dst)
		memmove(dst, c->data, size);
	c->tseq = c->dseq;	/* that sender's value is taken */
	/* cleared by the receiver, as in alef_recv() */
	c->hasdata = 0;
	changed(c);
	pthread_mutex_unlock(&c->m);
	return 1;
}

int
ALEF_csnd(AlefChan *c)
{
	int ready;

	pthread_mutex_lock(&c->m);
	ready = c->nbuf > 0 ? c->count < c->nbuf : (!c->hasdata && c->nrecv > 0);
	pthread_mutex_unlock(&c->m);
	return ready;
}

int
ALEF_crcv(AlefChan *c)
{
	int ready;

	pthread_mutex_lock(&c->m);
	ready = c->nbuf > 0 ? c->count > 0 : c->hasdata;
	pthread_mutex_unlock(&c->m);
	return ready;
}

#define SNDRCV(name, ctype) \
	ctype ALEF_snd##name(AlefChan *c, ctype v, int sig) \
	{ alef_chantype(c, sig, sizeof(v)); alef_send(c, &v, sizeof(v), sig); return v; } \
	ctype ALEF_rcv##name(AlefChan *c, int sig) \
	{ ctype v; alef_chantype(c, sig, sizeof(v)); alef_recv(c, &v, sizeof(v)); return v; }

SNDRCV(lint, long long)
SNDRCV(int, int)
SNDRCV(sint, short)
SNDRCV(flt, double)

int
ALEF_sndchar(AlefChan *c, int v, int sig)
{
	unsigned char b = (unsigned char)v;
	alef_chantype(c, sig, sizeof(b));
	alef_send(c, &b, sizeof(b), sig);
	return v;
}

int
ALEF_rcvchar(AlefChan *c, int sig)
{
	unsigned char b;
	alef_chantype(c, sig, sizeof(b));
	alef_recv(c, &b, sizeof(b));
	return b;
}

void*
ALEF_sndmem(AlefChan *c, void *v, int size, int sig)
{
	alef_chantype(c, sig, size);
	alef_send(c, v, size, sig);
	return v;
}

void*
ALEF_rcvmem(AlefChan *c, void *dst, int size, int sig)
{
	alef_chantype(c, sig, size);
	alef_recv(c, dst, size);
	return dst;
}
