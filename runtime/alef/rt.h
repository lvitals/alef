/*
 * libalef, portable: the Alef concurrency runtime for targets without
 * an operating system's threads - the Z80 family (CP/M and bare) and
 * RISC-V. The same interface as the POSIX libalef (alefrt.h): what the
 * compiler's lowering of proc/task/chan/alt/par/!{} calls.
 *
 * Every proc and task is a coroutine with its own stack, switched where
 * the program blocks or yields - a channel send or receive, an alt, a
 * par join, a lock, or termination - and, where the platform has a timer
 * interrupt (__alef_timerinit), when the timer preempts it: the
 * interrupt (ctx.s) calls __alef_preempt, which gives the processor to
 * the next ready task. Never inside the runtime: its entry points run in
 * a critical section (__alef_csenter/__alef_csleave, one instruction
 * each to enter and leave), and a preemption that comes there waits
 * until the outermost one is left. Every switch happens inside it; a
 * task's depth is its own, kept across the switch.
 *
 * What a target provides:
 *   __alef_swtch(save, sp)     switch stacks (one .s per architecture)
 *   __alef_stackinit(top)      a new stack whose first switch starts a task
 *   __alef_putc(c), __alef_getc(), __alef_exit(code), __alef_heapinit(base, limit)
 *                              the platform's console, exit and heap
 *   __alef_csenter(), __alef_csleave(), the timer interrupt (ctx.s)
 *   __alef_timerinit()         start the timer, if the platform has one
 *   __alef_eint()              interrupts on (where there is a timer)
 * No C library is used: the memory, copies and messages are this
 * runtime's. Each group of entry points is a member of its own
 * (sched.c, chan.c, chanint.c, chanlint.c, chanflt.c, chanmem.c, alt.c,
 * par.c, lock.c, lockadt.c, sleep.c, exits.c, mem.c,
 * check.c) so that a program links only what
 * it uses: on a 64 KiB processor a floating-point channel must not
 * cost a program that has none.
 */
/* an object's size: unsigned and as wide as int, which is what the
 * compiler passes malloc on these targets; addresses go through
 * unsigned long, which holds a pointer on all of them */
typedef unsigned int size_t;

void	*malloc(size_t);
void	free(void*);

void	__alef_swtch(void **save, void *sp);
void	*__alef_stackinit(char *top);
void	__alef_putc(int);
int	__alef_getc(void);
void	__alef_csenter(void);
void	__alef_csleave(void);
int	__alef_timerinit(void);	/* 1: a timer now interrupts */
void	__alef_eint(void);
void	__alef_exit(int);
void	terminate(void*);

typedef struct Task Task;
typedef struct Waiter Waiter;
typedef struct Alt Alt;
typedef struct AlefChan AlefChan;

enum { Ready, Blocked, Dead };

struct Task
{
	void	*sp;		/* saved by __alef_swtch */
	char	*stack;		/* nil: the program's own (main) stack */
	int	state;
	void	(*fn)(void*);
	void	*arg;
	Task	*next;		/* run queue */
	int	csdepth;	/* its critical-section depth while switched out */
};

/* A task waiting on a channel: its value (send) or its destination
 * (receive); in an alt, which case it is and the alt it belongs to. */
struct Waiter
{
	Task	*task;
	void	*ptr;
	int	size;
	int	sig;
	int	caseno;
	Alt	*alt;
	Waiter	*next;
	AlefChan	*chan;	/* an alt's case: its channel and direction */
	int	send;
};

struct Alt
{
	int	fired;		/* the case that completed, or -1 */
};

struct AlefChan
{
	int	nbuf;		/* buffered elements, 0: a rendezvous */
	int	size;
	int	sig;
	int	typed;		/* sig is bound */
	int	variant;	/* chan(T1, T2, ...): any element type */
	char	*buf;
	int	*bsig;		/* variant: each buffered element's type */
	int	head, count;
	Waiter	*sendq, *recvq;
};

/* sched.c */
extern Task	*__alef_cur;
Task	*__alef_self(void);
void	__alef_copy(void*, void*, int);
void	__alef_zero(void*, int);
int	__alef_min(int, int);
void	__alef_puts(char*);
void	__alef_fatal(char*);
void	*__alef_alloc(int);
void	__alef_ready(Task*);
void	__alef_block(void);
int	__alef_yield(void);
extern unsigned char	__alef_csdepth, __alef_pending;
void	__alef_preempt(void);
void	__alef_pendrun(void);
extern int	(*__alef_idle)(void);
void	__alef_spawn(void (*)(void*), void*);

/* chan.c */
void	__alef_chantype(AlefChan*, int);
int	__alef_trysend(AlefChan*, void*, int, int);
int	__alef_tryrecv(AlefChan*, void*, int, int);
int	__alef_cansend(AlefChan*, int);
int	__alef_canrecv(AlefChan*, int);
void	__alef_enqueue(Waiter**, Waiter*);
void	__alef_unqueue(Waiter**, Waiter*);
void	__alef_send(AlefChan*, void*, int, int);
void	__alef_recv(AlefChan*, void*, int, int);
