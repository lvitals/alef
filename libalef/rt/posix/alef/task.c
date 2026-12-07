/*
 * libalef `task`: real cooperative scheduling, replacing the
 * `identical to proc` placeholder alefrt.h used to document (see its
 * port note, now updated). Per users_guide.md's Tasks section: a task is a
 * co-routine multiplexed onto whichever single OS thread creates it -
 * the process's initial thread, or one started by ALEF_proc - never
 * its own pthread. Starting a task transfers control to it
 * immediately; it runs until it blocks on a channel operation or
 * terminates, at which point control passes to another runnable task
 * on the SAME OS thread, or, if none is ready, that OS thread itself
 * blocks until one becomes runnable. M procs (pthreads), each hosting
 * its own N cooperatively-scheduled tasks: the M:N split the design's
 * the implementation note anticipated.
 *
 * Integration with chan.c and alt.c: a task that must wait on a
 * channel (a send, a receive, an alt) does not block its thread - the
 * other tasks there must keep running. It hangs a link on each channel
 * it waits for (chanint.h) and parks: off the ready queue until one of
 * those channels changes and alef_taskwake() puts it back, from
 * whichever thread made the change. With no task ready the thread
 * sleeps on its scheduler's condvar - no polling. A thread that never
 * calls ALEF_task keeps plain pthread blocking (alef_taskactive() is
 * false for it).
 *
 * Stack switching: ucontext's getcontext/makecontext/swapcontext/
 * setcontext (POSIX.1-2001; marked obsolescent, not removed, by
 * POSIX.1-2008 - still present in every target libc this port cares
 * about: glibc, musl, the BSDs, macOS). This is the portable, standard
 * way to switch user-space stacks in C; the alternative
 * (setjmp/longjmp across a hand-built stack) is undefined behavior
 * outside the frame that called setjmp, not a real option here.
 *
 * The OS thread's original context remains the scheduler's root. If
 * that root calls terminate() while tasks are still alive, it waits
 * in swapcontext rather than being discarded. The last task returns
 * to it, so the root can unmap that task's stack before pthread_exit.
 * This also gives every allocated task stack one uniform lifetime.
 * Stacks use mmap with inaccessible guard pages at both ends: a
 * downward overflow or an upward overrun faults at the boundary
 * instead of silently corrupting another allocation.
 */
/* ucontext.h (see the file header above) needs the X/Open and POSIX
 * feature macros under -std=c99. No <u.h>/<libc.h> here (unlike
 * proc.c): this file calls nothing from either. */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 700
#endif
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>
#include "alefrt.h"

/*
 * ThreadSanitizer follows one stack per OS thread; a task switch
 * (swapcontext/setcontext) moves to another stack behind its back, and
 * it then reports nonsense or crashes. Built with -fsanitize=thread
 * (make test-tsan), every task is a TSan fiber and every switch is
 * announced first - TASKSWITCH, immediately before each swap/setcontext.
 * A macro, not a function: nothing instrumented may run between the
 * announcement and the switch (a function's own return would be
 * recorded on the new fiber's shadow stack, which then underflows).
 */
#if defined(__SANITIZE_THREAD__)
#define TSANFIBER 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define TSANFIBER 1
#endif
#endif
#ifdef TSANFIBER
#include <sanitizer/tsan_interface.h>
#endif

/*
 * Valgrind, likewise, follows one stack per thread: register each
 * task's stack with it so a switch is not read as a wild stack pointer
 * (make valgrind-runtime). The requests are a few no-op instructions
 * when not running under it. GCC/Clang only: alefc builds this file
 * too (the -6 and PIC runtimes), and valgrind.h is inline assembly.
 */
#if !defined(__alefc__) && defined(__has_include)
#if __has_include(<valgrind/valgrind.h>)
#include <valgrind/valgrind.h>
#define ALEFVALGRIND 1
#endif
#endif

extern void		alef_procend(void);
extern int		ALEF_stack;	/* proc.c */

int ALEFstack = 256*1024;

enum
{
	Taskstackmin	= 16*1024,
};

typedef struct Task Task;
struct Task
{
	ucontext_t	ctx;
	unsigned char	*stack;	/* usable range; nil for the original context */
	void		*stackmap;
	size_t		stackmapsize;
	void		(*fn)(void*);
	void		*arg;
	Task		*next;	/* ready-queue link */
	void		*fiber;	/* TSan fiber (TSANFIBER builds only) */
	struct Sched	*sched;	/* the OS thread's scheduler it runs on */
	unsigned	vgstack;	/* Valgrind's id for stack (ALEFVALGRIND) */
	int		parked;	/* off the ready queue, waiting (alef_taskpark) */
	int		wakeup;	/* woken before it parked: don't */
};

#ifdef TSANFIBER
#define TASKSWITCH(t)	__tsan_switch_to_fiber((t)->fiber, 0)
#else
#define TASKSWITCH(t)	((void)0)
#endif

typedef struct Sched Sched;
struct Sched
{
	/*
	 * qm guards the ready queue and the tasks' parked/wakeup: a task
	 * parked on a channel is made ready again by whichever thread
	 * changes that channel (alef_taskwake). The thread sleeps on qcv
	 * while none of its tasks is ready.
	 */
	pthread_mutex_t	qm;
	pthread_cond_t	qcv;
	Task	*running;
	Task	*readyhead;
	Task	*readytail;
	Task	*zombie;	/* previous task, safe to free once we're
				 * running on a different stack - see
				 * switchto() */
	int	living;		/* tasks alive on this OS thread, including `running` */
	Task	*root;		/* original pthread stack/context */
	int	rootdead;	/* root called terminate; retained only for cleanup */
};

static pthread_key_t	schedkey;
static pthread_once_t	schedkeyonce = PTHREAD_ONCE_INIT;

static void
mkschedkey(void)
{
	pthread_key_create(&schedkey, 0);
}

static Sched*
sched(void)
{
	pthread_once(&schedkeyonce, mkschedkey);
	return pthread_getspecific(schedkey);
}

/*
 * Lazily engages this OS thread's scheduler, wrapping whatever is
 * currently executing (the process's initial thread, or a fresh
 * ALEF_proc's start()) as that scheduler's first Task - a sentinel
 * with no separately-allocated stack (it already has a perfectly
 * good one: the real OS thread stack it's running on). Idempotent.
 */
static Sched*
mkschedif(void)
{
	Sched *s;
	Task *t;

	s = sched();
	if(s)
		return s;
	s = malloc(sizeof(Sched));
	t = malloc(sizeof(Task));
	t->stack = 0;
	t->stackmap = 0;
	t->stackmapsize = 0;
	t->fn = 0;
	t->arg = 0;
	t->next = 0;
#ifdef TSANFIBER
	t->fiber = __tsan_get_current_fiber();	/* the thread's own */
#else
	t->fiber = 0;
#endif
	t->sched = s;
	t->parked = 0;
	t->wakeup = 0;
	pthread_mutex_init(&s->qm, 0);
	pthread_cond_init(&s->qcv, 0);
	s->running = t;
	s->readyhead = 0;
	s->readytail = 0;
	s->zombie = 0;
	s->living = 1;
	s->root = t;
	s->rootdead = 0;
	pthread_setspecific(schedkey, s);
	return s;
}

static void
enqueue(Sched *s, Task *t)
{
	t->next = 0;
	if(s->readytail)
		s->readytail->next = t;
	else
		s->readyhead = t;
	s->readytail = t;
}

static Task*
dequeue(Sched *s)
{
	Task *t;

	t = s->readyhead;
	if(t == 0)
		return 0;
	s->readyhead = t->next;
	if(s->readyhead == 0)
		s->readytail = 0;
	return t;
}

/* Frees the task orphaned by the PREVIOUS switch, if any. Always
 * safe here: by the time any switchto() call runs, nothing has
 * executed on the previous zombie's stack since it was set (that
 * switch's own caller is the only thing that could have, and it's
 * the one calling us now, from a different task's stack already). */
static void
freetask(Task *t)
{
#ifdef TSANFIBER
	if(t->stack != 0)	/* not the root, whose fiber is the thread's */
		__tsan_destroy_fiber(t->fiber);
#endif
#ifdef ALEFVALGRIND
	if(t->stack != 0)
		VALGRIND_STACK_DEREGISTER(t->vgstack);
#endif
	if(t->stackmap)
		munmap(t->stackmap, t->stackmapsize);
	free(t);
}

static void
reapzombie(Sched *s)
{
	if(s->zombie == 0)
		return;
	freetask(s->zombie);
	s->zombie = 0;
}

static void
freesched(Sched *s)
{
	reapzombie(s);
	pthread_setspecific(schedkey, 0);
	pthread_cond_destroy(&s->qcv);
	pthread_mutex_destroy(&s->qm);
	free(s->root);
	free(s);
}

/* The next ready task, sleeping until there is one (caller holds s->qm).
 * Only this thread takes tasks off its queue; others only add to it. */
static Task*
nextready(Sched *s)
{
	Task *t;

	while((t = dequeue(s)) == 0)
		pthread_cond_wait(&s->qcv, &s->qm);
	return t;
}

static void
allocstack(Task *t)
{
	long p;
	int requested;
	size_t usable, total;
	void *map;

	p = sysconf(_SC_PAGESIZE);
	if(p <= 0)
		abort();
	requested = ALEF_stack > 0 ? ALEF_stack : ALEFstack;
	if(requested < Taskstackmin)
		requested = Taskstackmin;
	usable = ((size_t)requested + (size_t)p - 1) & ~((size_t)p - 1);
	if(usable > SIZE_MAX - 2*(size_t)p)
		abort();
	total = usable + 2*(size_t)p;
	map = mmap(0, total, PROT_NONE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
	if(map == MAP_FAILED)
		abort();
	t->stack = (unsigned char*)map + p;
	if(mprotect(t->stack, usable, PROT_READ|PROT_WRITE) != 0) {
		munmap(map, total);
		abort();
	}
	t->stackmap = map;
	t->stackmapsize = total;
#ifdef ALEFVALGRIND
	t->vgstack = VALGRIND_STACK_REGISTER(t->stack, t->stack + usable);
#endif
	t->ctx.uc_stack.ss_sp = t->stack;
	t->ctx.uc_stack.ss_size = usable;
}

static void
switchto(Sched *s, Task *next)
{
	reapzombie(s);
	s->running = next;
}

int
alef_taskactive(void)
{
	return sched() != 0;
}

/*
 * A voluntary yield (a task spinning on a held lock, adtlock.c): run
 * another ready task if there is one. 0 if there was none - the caller
 * then backs off the way a plain thread would.
 */
int
alef_taskyield(void)
{
	Sched *s;
	Task *cur, *next;

	s = sched();
	cur = s->running;
	pthread_mutex_lock(&s->qm);
	next = dequeue(s);
	if(next == 0) {
		pthread_mutex_unlock(&s->qm);
		return 0;
	}
	enqueue(s, cur);
	pthread_mutex_unlock(&s->qm);
	switchto(s, next);
	TASKSWITCH(next);
	swapcontext(&cur->ctx, &next->ctx);
	return 1;
}

/* The running task, for a channel to wake later (chan.c, alt.c). */
void*
alef_taskself(void)
{
	return sched()->running;
}

/*
 * Make a parked task ready again, from any thread. A task not parked
 * yet - between hanging its link on a channel and alef_taskpark() -
 * notes the wake-up instead, and its park returns at once.
 */
void
alef_taskwake(void *v)
{
	Task *t;
	Sched *s;

	t = v;
	s = t->sched;
	pthread_mutex_lock(&s->qm);
	if(t->parked) {
		t->parked = 0;
		enqueue(s, t);
		pthread_cond_signal(&s->qcv);
	} else
		t->wakeup = 1;
	pthread_mutex_unlock(&s->qm);
}

/*
 * Wait off the ready queue until alef_taskwake(): run the other ready
 * tasks meanwhile, or sleep the thread when there are none - no
 * polling. The caller has hung a link that wakes it on each channel it
 * waits for, and re-checks its condition on return (a wake-up can be
 * for a change that is not the one it wanted).
 */
void
alef_taskpark(void)
{
	Sched *s;
	Task *cur, *next;

	s = sched();
	cur = s->running;
	pthread_mutex_lock(&s->qm);
	if(cur->wakeup) {
		cur->wakeup = 0;
		pthread_mutex_unlock(&s->qm);
		return;
	}
	cur->parked = 1;
	next = nextready(s);
	pthread_mutex_unlock(&s->qm);
	if(next == cur)		/* woken while the thread slept on its stack */
		return;
	switchto(s, next);
	TASKSWITCH(next);
	swapcontext(&cur->ctx, &next->ctx);
}

static void
trampoline(void)
{
	Sched *s;
	Task *t;

	s = sched();
	t = s->running;
	t->fn(t->arg);
	terminate(0);
}

/*
 * A new task's context, starting at trampoline(). Kept out of
 * ALEF_task(): getcontext() is a returns-twice call, and the locals
 * live across it there drew -Wclobbered (this one never resumes -
 * makecontext() replaces what it saved).
 */
static void
initctx(Task *t)
{
	getcontext(&t->ctx);
	allocstack(t);
	t->ctx.uc_link = 0;	/* trampoline() ends via terminate(), never by returning */
	makecontext(&t->ctx, trampoline, 0);
}

void
ALEF_task(void (*fn)(void*), void *arg)
{
	Sched *s;
	Task *t, *cur;

	s = mkschedif();
	t = malloc(sizeof(Task));
	t->stack = 0;
	t->stackmap = 0;
	t->stackmapsize = 0;
	t->fn = fn;
	t->arg = arg;
	t->next = 0;
#ifdef TSANFIBER
	t->fiber = __tsan_create_fiber(0);
#else
	t->fiber = 0;
#endif
	t->sched = s;
	t->parked = 0;
	t->wakeup = 0;

	initctx(t);

	s->living++;
	cur = s->running;
	pthread_mutex_lock(&s->qm);
	enqueue(s, cur);
	pthread_mutex_unlock(&s->qm);
	switchto(s, t);
	TASKSWITCH(t);
	swapcontext(&cur->ctx, &t->ctx);
}

/*
 * terminate(): per users_guide.md, ends the CALLING task (returning from its
 * entry function - see trampoline() above - has the same effect); if
 * it was the last task on this OS thread, the process itself ends
 * (alef_procend(), proc.c) exactly as it always has for a plain
 * proc/main thread that never called ALEF_task. If the original
 * context ended first, it is resumed solely to reclaim this final
 * task's stack before ending the process thread.
 */
void
terminate(void *msg)
{
	Sched *s;
	Task *cur, *next;

	(void)msg;
	s = sched();
	if(s == 0) {
		alef_procend();
		return;	/* unreachable: alef_procend() never returns */
	}

	cur = s->running;
	if(--s->living == 0) {
		if(cur != s->root && s->rootdead) {
			reapzombie(s);
			s->zombie = cur;
			s->running = s->root;
			TASKSWITCH(s->root);
			setcontext(&s->root->ctx);
		}
		freesched(s);
		alef_procend();
		return;
	}

	/* Other tasks are alive, but may all be parked on channels: wait
	 * (on this dying task's stack, still ours) until one is ready. */
	pthread_mutex_lock(&s->qm);
	next = nextready(s);
	pthread_mutex_unlock(&s->qm);
	if(cur == s->root) {
		s->rootdead = 1;
		s->running = next;
		TASKSWITCH(next);
		swapcontext(&cur->ctx, &next->ctx);
		/* The final task returns here solely so its stack can be freed. */
		freesched(s);
		alef_procend();
		return;
	}
	switchto(s, next);
	s->zombie = cur;
	TASKSWITCH(next);
	setcontext(&next->ctx);
}
