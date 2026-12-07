/*
 * libalef proc: see include/compat/alefrt.h - spawns a real pthread,
 * preemptively scheduled by the OS exactly like a Plan 9 process.
 * (`task`'s cooperative scheduling lives in task.c, not here - see
 * that file's header for why it no longer has anything to do with
 * pthread_create.)
 *
 * `live` tracks how many *processes* (this program's initial thread,
 * plus one per ALEF_proc) are still alive, so that alef_procend() -
 * called once per process, whether directly by a plain proc/main
 * thread's own terminate() or, for a thread that used `task`, only
 * once that process's very last task ends (task.c) - can have the
 * last one to end call exits() on the whole program instead of just
 * ending its own thread. This is unchanged from before task.c
 * existed; what changed is who calls it and when.
 */
#include <u.h>
#include <libc.h>
#include <pthread.h>
#include <stdlib.h>
#include "alefrt.h"

/*
 * users_guide.md, "Miscellaneous Features". ALEF_stack: bytes of stack
 * for each proc and task created after it is set; 0 keeps the defaults
 * (the system's for a proc, ALEFstack for a task). ALEF_rflags: the
 * resources a proc shares with its parent under Plan 9's rfork. Here a
 * proc is a thread, which shares everything and is never waited for -
 * exactly the default, RFPROC|RFMEM|RFNOWAIT. Any other value asks for
 * what a thread cannot give (a separate memory image, say), so it is
 * refused when the proc is created rather than silently ignored.
 */
int	ALEF_stack;
int	ALEF_rflags = RFPROC|RFMEM|RFNOWAIT;

/* the least a thread may have (a function: newer glibc computes it) */
static size_t
minprocstack(void)
{
#ifdef PTHREAD_STACK_MIN
	return PTHREAD_STACK_MIN;
#else
	return 16*1024;		/* Linux's; not every libc defines it */
#endif
}

/* the original's name for vseprint (users_guide.md, "The ... Formal
 * Parameter": doprint(buf, e, fmt, ...)) */
char*
doprint(char *buf, char *e, char *fmt, va_list args)
{
	return vseprint(buf, e, fmt, args);
}

typedef struct Trampoline Trampoline;
struct Trampoline
{
	void	(*fn)(void*);
	void	*arg;
};

static pthread_mutex_t	livem = PTHREAD_MUTEX_INITIALIZER;
static int		live = 1;

static void*
start(void *v)
{
	Trampoline *t = v;
	void (*fn)(void*) = t->fn;
	void *arg = t->arg;

	free(t);
	pthread_detach(pthread_self());
	fn(arg);
	terminate(0);
	return 0;
}

void
ALEF_proc(void (*fn)(void*), void *arg)
{
	Trampoline *t;
	pthread_t tid;

	pthread_mutex_lock(&livem);
	live++;
	pthread_mutex_unlock(&livem);

	if(ALEF_rflags != (RFPROC|RFMEM|RFNOWAIT))
		sysfatal("proc: ALEF_rflags %#x: a proc is a thread here, so only "
			"RFPROC|RFMEM|RFNOWAIT (%#x) is possible", ALEF_rflags,
			RFPROC|RFMEM|RFNOWAIT);
	t = malloc(sizeof(Trampoline));
	t->fn = fn;
	t->arg = arg;
	if(ALEF_stack > 0) {
		pthread_attr_t a;
		size_t sz;

		sz = (size_t)ALEF_stack;
		if(sz < minprocstack())
			sz = minprocstack();
		pthread_attr_init(&a);
		pthread_attr_setstacksize(&a, sz);
		if(pthread_create(&tid, &a, start, t) != 0)
			sysfatal("ALEF_proc: pthread_create: %r");
		pthread_attr_destroy(&a);
	} else if(pthread_create(&tid, 0, start, t) != 0)
		sysfatal("ALEF_proc: pthread_create: %r");
}

/* Ends the calling process (this program's initial thread, or one
 * ALEF_proc started): the last one to do so calls exits(0) for the
 * whole program; every other one just ends its own thread. Called
 * from terminate() (task.c) - directly, for a thread that never used
 * `task`, or once that thread's task scheduler has no task left. */
void
alef_procend(void)
{
	int last;

	pthread_mutex_lock(&livem);
	last = (--live == 0);
	pthread_mutex_unlock(&livem);
	if(last)
		exits(0);
	pthread_exit(0);
}
