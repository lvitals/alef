/*
 * This file does not exist in Plan9-Archive/alef. It is this port's
 * Phase 3 deliverable: `libalef`, the small POSIX/pthread runtime
 * that Phase 2's C99 generator (alef-cc/codegen_c.c) emits calls into for
 * every Alef concurrency primitive (proc/task/chan/alt/check) - the
 * work each native backend's own small Alef-source runtime
 * (sys/src/alef/lib/rt: proc.l, chan.l, select.l, task.l, sched.l,
 * rendez.l, running atop Plan 9's rfork()+rendezvous()) used to do.
 *
 * Naming: every symbol the generated C calls uses the exact name
 * alef-cc/type2.c's typeinit()/alef-cc/codegen_c.c's outinit() already
 * synthesize references for (ALEF_proc, ALEF_sndint, ALEF_rcvint,
 * ...) - ported code, not this file, is the source of truth for
 * those names; see the tyconst[] table in type2.c and the runtime[]
 * table in outinit().
 *
 * Deliberate simplifications, documented rather than hidden:
 *  - `task` *is* real cooperative M:N scheduling now (see
 *    libalef/rt/posix/alef/task.c): a ucontext-based co-routine
 *    multiplexed onto whichever single OS thread creates it (the
 *    process's initial thread, or one started by ALEF_proc), never
 *    its own pthread. Exactly one task per OS thread runs at a time;
 *    it switches only at a channel send/receive or ALEF_doselect
 *    call, or termination, per users_guide.md - not yet at a QLock
 *    (guarded blocks are out of scope for now, see below). Task stacks
 *    have guard pages and are reclaimed even when the original context
 *    ends before the thread's last task.
 *  - Channels are always synchronous/unbuffered rendezvous points,
 *    even when `alloc` supplies a buffer count: the count is accepted
 *    and ignored. Every one of this port's own samples (samples/) only
 *    ever allocates unbuffered channels, so this doesn't yet block
 *    anything real; buffering is future work.
 *  - The per-channel-element signature every send/receive/alt case
 *    carries (`typesig()`) is bound on the first operation. A later
 *    operation compiled with a different element type aborts with a
 *    diagnostic before copying bytes with incompatible semantics.
 *  - `ALEF_sndmem`/`ALEF_rcvmem` (complex - aggr/adt/union/poly -
 *    channel elements) are declared but not implemented: none of
 *    this port's samples send a complex type over a channel yet, and
 *    getting the by-value copy semantics right deserves its own pass
 *    together with real test coverage, not a guess bundled in here.
 */
#ifndef ALEFRT_H
#define ALEFRT_H

#include <stddef.h>

typedef struct AlefChan AlefChan;

/* Channel lifecycle: alloc()/unalloc() (nbuf, elemsize as bytes). */
AlefChan	*ALEF_chana(int nbuf, int size);
AlefChan	*ALEF_chanva(int nbuf, int size);	/* chan(T1, T2, ...): size is the largest */
void		ALEF_chanu(AlefChan *c);

/* Per-element-type send/receive - see type2.c's tyconst[] table. */
long long	ALEF_sndlint(AlefChan *c, long long v, int sig);
long long	ALEF_rcvlint(AlefChan *c, int sig);
int		ALEF_sndint(AlefChan *c, int v, int sig);
int		ALEF_rcvint(AlefChan *c, int sig);
short		ALEF_sndsint(AlefChan *c, short v, int sig);
short		ALEF_rcvsint(AlefChan *c, int sig);
int		ALEF_sndchar(AlefChan *c, int v, int sig);
int		ALEF_rcvchar(AlefChan *c, int sig);
double		ALEF_sndflt(AlefChan *c, double v, int sig);
double		ALEF_rcvflt(AlefChan *c, int sig);
void		*ALEF_sndmem(AlefChan *c, void *v, int size, int sig);
void		*ALEF_rcvmem(AlefChan *c, void *dst, int size, int sig);

/* Non-blocking readiness test for the `?`/`!` channel operators. */
int	ALEF_csnd(AlefChan *c);
int	ALEF_crcv(AlefChan *c);

/*
 * `alt`: one case per channel operation, `ALEF_doselect` blocks until
 * exactly one is ready, performs it, and returns its index (into
 * `cases`) so the generated switch can run that case's body.
 * `isSend` selects which of `val`/`sig` (send: value to transmit) or
 * `dst` (recv: where to store the received value) is used; `dst` may
 * be nil for a `case <-c:` that discards the received value.
 */
typedef struct AlefAltCase
{
	AlefChan	*chan;
	int		isSend;
	void		*val;	/* send: pointer to the value to send */
	void		*dst;	/* recv: where to copy the result, or nil */
	int		size;	/* element size in bytes */
	int		sig;
} AlefAltCase;

int	ALEF_doselect(AlefAltCase *cases, int ncase);

/* proc/task: fn(arg) runs concurrently; arg is caller-owned (usually
 * a heap block the generated trampoline frees once fn returns). */
void	ALEF_proc(void (*fn)(void*), void *arg);
void	ALEF_task(void (*fn)(void*), void *arg);
extern int ALEFstack;	/* requested bytes per task; minimum 16 KiB */
extern int ALEF_stack;	/* users_guide.md: per proc/task stack, 0 = defaults */
extern int ALEF_rflags;	/* users_guide.md: only RFPROC|RFMEM|RFNOWAIT */

/*
 * `par { s1; s2; … }`: run n arms, each `fns[i](frame)`, with true
 * parallelism (n-1 pthreads + the entering thread runs the last arm).
 * `frame` is the enclosing function's frame pointer so arms can share
 * automatics; it may be nil when arms need no shared locals.
 */
void	ALEF_par(void (**fns)(void*), int n, void *frame);

/*
 * Guarded blocks (`!{`): mutual exclusion. The compiler emits a static
 * AlefLock per site and wraps the body with lock/unlock. Opaque so
 * freestanding headers need not see pthread.h; size matches Linux
 * x86_64 pthread_mutex_t.
 */
typedef struct AlefLock
{
	unsigned char	_m[40];
} AlefLock;

void	ALEF_lockinit(AlefLock *l);
void	ALEF_lock(AlefLock *l);
void	ALEF_unlock(AlefLock *l);

/*
 * Per-site guarded blocks (`!{`): the compiler emits one zeroed, static
 * AlefGuard per site in the unit that contains it, so sites never
 * collide across units and there is no limit on their number. The
 * lock is initialised on first entry.
 */
typedef struct AlefGuard
{
	int		inited;
	AlefLock	l;
} AlefGuard;

void	ALEF_guardenter(AlefGuard *g);
void	ALEF_guardleave(AlefGuard *g);

/*
 * terminate(): ends the calling proc/task; once the last live one
 * ends, it calls exits(0) itself - exits() (Plan9-flavored, taking a
 * "why" string) is not reimplemented here: it's exactly the one
 * libalef/rt/common/fmt/main.c and this project's own compiler already use
 * (include/compat/libc.h), so generated user code links against and
 * calls that one directly, matching users_guide.md's documented meaning for
 * both functions one-for-one.
 */
void	terminate(void *msg);

/* `check`'s failure handler; user code may override ALEFcheck itself
 * (users_guide.md's documented extension point) - see check.c. */
extern void	(*ALEFcheck)(unsigned char *loc, unsigned char *msg);
void		ALEFcheckdflt(unsigned char *loc, unsigned char *msg);

#endif
