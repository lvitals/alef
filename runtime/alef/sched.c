/*
 * libalef, portable: the scheduler, proc/task and terminate, and the
 * small helpers every other member uses.
 */
#include "rt.h"


int	ALEFstack;		/* bytes of stack per proc/task; 0: default */
int	ALEF_stack;
int	ALEF_rflags;

Task		*__alef_cur;
/* the critical section's depth, and a preemption that came inside it */
unsigned char	__alef_csdepth, __alef_pending;
/* when no task is ready: wake a sleeping one and return 1 (sleep.c) */
int		(*__alef_idle)(void);
static Task	maintask;
static Task	*runq, *runtail;
static Task	*dead;		/* finished: its stack is freed by the next task */
static int	ntasks = 1;	/* live, the main one included */
static int	timer;		/* __alef_timerinit called: 1 started, -1 none */

/* the entry points (at the end) */
void	__alef_spawn(void (*fn)(void*), void *arg);
int	__alef_yield(void);
void	terminate(void *msg);

/* the running task; before the first proc, the program's own */
Task*
__alef_self(void)
{
	if(__alef_cur == 0)
		__alef_cur = &maintask;
	return __alef_cur;
}

/* ---- small helpers: no libc ---- */

void
__alef_copy(void *dst, void *src, int n)
{
	char *d = dst, *s = src;

	while(n-- > 0)
		*d++ = *s++;
}

void
__alef_zero(void *p, int n)
{
	char *d = p;

	while(n-- > 0)
		*d++ = 0;
}

int
__alef_min(int a, int b)
{
	return a < b ? a : b;
}

void
__alef_puts(char *s)
{
	while(*s)
		__alef_putc(*s++);
}

void
__alef_fatal(char *msg)
{
	__alef_puts("alef: ");
	__alef_puts(msg);
	__alef_puts("\r\n");
	__alef_exit(1);
}

void*
__alef_alloc(int n)
{
	void *p;

	p = malloc(n);
	if(p == 0)
		__alef_fatal("out of memory");
	__alef_zero(p, n);
	return p;
}

/* ---- the scheduler ---- */

void
__alef_ready(Task *t)
{
	t->state = Ready;
	t->next = 0;
	if(runtail)
		runtail->next = t;
	else
		runq = t;
	runtail = t;
}

static Task*
nextready(void)
{
	Task *t;

	t = runq;
	if(t) {
		runq = t->next;
		if(runq == 0)
			runtail = 0;
	}
	return t;
}

static void
reap(void)
{
	if(dead != 0 && dead != __alef_cur) {
		free(dead->stack);
		free(dead);
		dead = 0;
	}
}

/* run another task; the current one is already queued, blocked or dead */
static void
reschedule(void)
{
	Task *t, *me;

	t = nextready();
	if(t == 0 && __alef_cur->state != Ready && __alef_idle != 0 && __alef_idle())
		t = nextready();
	if(t == 0) {
		if(__alef_cur->state == Ready)
			return;
		if(ntasks == 0 || __alef_cur->state == Dead)
			__alef_exit(0);
		__alef_fatal("deadlock: every proc and task is blocked");
	}
	if(t == __alef_cur)
		return;
	me = __alef_cur;
	__alef_cur = t;
	me->csdepth = __alef_csdepth;
	__alef_swtch(&me->sp, t->sp);
	__alef_csdepth = me->csdepth;
	/* a tick while switching is spent: the task back here gets a whole
	 * time slice. A switch the timer made ran with interrupts off; back
	 * here, inside the critical section, they are safe on again */
	__alef_pending = 0;
	if(timer > 0)
		__alef_eint();
	reap();
}

void
__alef_block(void)
{
	__alef_self()->state = Blocked;
	reschedule();
}

/* let the other ready tasks run first; 0 when there is none */
static int
__alef_yield0(void)
{
	Task *me;

	me = __alef_self();
	if(runq == 0)
		return 0;
	__alef_ready(me);
	reschedule();
	return 1;
}

/* where every new task starts: called by __alef_stackinit's frame */
void
alef_taskmain(void)
{
	reap();
	/* a new task starts outside the critical section it was switched in,
	 * interrupts on (the switch may have been the timer's) */
	__alef_csdepth = 0;
	__alef_pending = 0;
	if(timer > 0)
		__alef_eint();
	__alef_cur->fn(__alef_cur->arg);
	terminate(0);
}

/*
 * The timer interrupt (ctx.s), interrupts off: outside the runtime the
 * running task gives the processor to the next ready one; inside it the
 * preemption waits for the critical section's end (__alef_csleave).
 */
void
__alef_preempt(void)
{
	Task *me;

	if(__alef_csdepth != 0) {
		__alef_pending = 1;
		return;
	}
	__alef_csdepth = 1;
	me = __alef_self();
	if(runq != 0 && me->state == Ready) {
		__alef_ready(me);
		reschedule();
	}
	__alef_csdepth = 0;
}

/* the outermost critical section ended with a preemption pending */
void
__alef_pendrun(void)
{
	__alef_pending = 0;
	__alef_preempt();
}

static void
__alef_spawn0(void (*fn)(void*), void *arg)
{
	Task *t;
	int n;

	__alef_self();
	if(ntasks == 1 && timer == 0)
		/* more than one task: the platform's timer preempts them */
		timer = __alef_timerinit() ? 1 : -1;
	n = ALEF_stack ? ALEF_stack : ALEFstack;
	if(n <= 0)
		n = sizeof(void*) == 2 ? 4096 : 65536;
	t = __alef_alloc(sizeof(Task));
	t->stack = __alef_alloc(n);
	t->fn = fn;
	t->arg = arg;
	t->sp = __alef_stackinit(t->stack + n);
	ntasks++;
	__alef_ready(t);
}

void
ALEF_proc(void (*fn)(void*), void *arg)
{
	__alef_spawn(fn, arg);
}

void
ALEF_task(void (*fn)(void*), void *arg)
{
	__alef_spawn(fn, arg);
}

/* terminate(): the calling proc or task ends; the program ends with the last */
static void
terminate0(void *msg)
{
	Task *me;

	(void)msg;
	me = __alef_self();
	ntasks--;
	me->state = Dead;
	if(me != &maintask)
		dead = me;
	if(ntasks == 0)
		__alef_exit(0);
	reschedule();
	__alef_fatal("terminated task resumed");
}

/* the entry points, each inside the runtime's critical section (rt.h) */

void
__alef_spawn(void (*fn)(void*), void *arg)
{
	__alef_csenter();
	__alef_spawn0(fn, arg);
	__alef_csleave();
}

int
__alef_yield(void)
{
	int res;

	__alef_csenter();
	res = __alef_yield0();
	__alef_csleave();
	return res;
}

void
terminate(void *msg)
{
	__alef_csenter();
	terminate0(msg);
	__alef_csleave();
}
