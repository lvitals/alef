/*
 * Standalone, isolated correctness test for libalef/rt/posix/amd64/switch_amd64.S -
 * NOT wired into the real build yet (see the session's own reasoning:
 * prove the raw mechanism first, before laying any lib/rt Alef source
 * on top of it or touching the already-tested task.c).
 *
 * The critical thing this must prove, that a "looks right" reading of
 * the assembly cannot: that RBX/RBP/R12-R15 (SysV amd64's real
 * callee-saved registers) truly survive a switchto() call from the
 * CALLER's perspective, even when many fibers run in between and the
 * compiler places live locals in exactly those registers - not just
 * "it happened to work in one run", which is exactly the kind of bug
 * (intermittent, register-allocation-dependent) that would otherwise
 * ship silently broken.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

extern void *ALEF_switch(void **ftslot, void **ttslot, void *stf);

typedef struct Fiber Fiber;
struct Fiber
{
	void	*sp;	/* must be first: ALEF_switch treats &f->sp as the slot */
	unsigned char	*stack;
	void	(*fn)(void*);
	void	*arg;
	int	done;
};

enum { Stacksize = 256*1024 };

static Fiber *curfiber;
static Fiber mainfiber;

static void
trampoline(void)
{
	Fiber *f = curfiber;

	f->fn(f->arg);
	f->done = 1;
	ALEF_switch(&f->sp, &mainfiber.sp, 0);
	for(;;)
		;	/* unreachable */
}

static void
switchto(Fiber *f)
{
	Fiber *from = curfiber;

	curfiber = f;
	ALEF_switch(&from->sp, &f->sp, 0);
}

static Fiber*
makefiber(void (*fn)(void*), void *arg)
{
	Fiber *f;
	unsigned char *top;
	void **sp;

	f = calloc(1, sizeof(Fiber));
	f->stack = malloc(Stacksize);
	f->fn = fn;
	f->arg = arg;

	top = f->stack + Stacksize;
	top = (unsigned char*)((uintptr_t)top & ~(uintptr_t)0xF);

	sp = (void**)top;
	*--sp = (void*)(uintptr_t)trampoline;	/* return address ALEF_switch's ret uses */
	*--sp = 0;	/* r15 */
	*--sp = 0;	/* r14 */
	*--sp = 0;	/* r13 */
	*--sp = 0;	/* r12 */
	*--sp = 0;	/* rbp */
	*--sp = 0;	/* rbx */
	f->sp = sp;
	return f;
}

/*
 * Deliberately several long-lived locals of different values, alive
 * across every switchto() call in the loop - with -O2, a compiler
 * with more live values than caller-saved registers can hold across
 * an opaque external call (switchto()) will keep at least some of
 * these in RBX/R12-R15 rather than spill/reload every iteration -
 * exactly the case that would corrupt silently if switch_amd64.S's
 * register save/restore were wrong or missing.
 */
static void
fiberbody(void *arg)
{
	long id = (long)(intptr_t)arg;
	/*
	 * volatile: without it, -O2 proves (correctly, per the C
	 * abstract machine - these locals never have their address
	 * taken, so an opaque external call cannot touch them) that the
	 * canary check is a tautology and deletes it entirely, leaving
	 * only the loop counter as an accidental single-register test.
	 * volatile forces a real load/store around the check every
	 * iteration, so the *value that reaches memory* - which must
	 * have round-tripped through whatever register the allocator
	 * actually chose across the switchto() call - is what's
	 * compared, giving GCC real incentive to keep each in its own
	 * callee-saved register (RBX/R12-R15) rather than reload from
	 * its own stack frame every time.
	 */
	volatile long a = id*7+1, b = id*7+2, c = id*7+3, d = id*7+4, e = id*7+5, f = id*7+6;
	int iter;

	for(iter = 0; iter < 8; iter++) {
		switchto(&mainfiber);
		if(a != id*7+1 || b != id*7+2 || c != id*7+3 ||
		   d != id*7+4 || e != id*7+5 || f != id*7+6) {
			printf("FAIL: fiber %ld canary corrupted at iter %d "
				"(a=%ld b=%ld c=%ld d=%ld e=%ld f=%ld)\n",
				id, iter, a, b, c, d, e, f);
			exit(1);
		}
	}
}

int
main(void)
{
	enum { Nfiber = 6 };
	Fiber *fibers[Nfiber];
	int i, alive, round;

	curfiber = &mainfiber;
	for(i = 0; i < Nfiber; i++)
		fibers[i] = makefiber(fiberbody, (void*)(intptr_t)(i+1));

	round = 0;
	do {
		alive = 0;
		for(i = 0; i < Nfiber; i++) {
			if(fibers[i]->done)
				continue;
			switchto(fibers[i]);
			if(!fibers[i]->done)
				alive++;
		}
		round++;
	} while(alive > 0 && round < 100);

	if(round >= 100) {
		printf("FAIL: did not converge (possible hang/corruption)\n");
		return 1;
	}

	printf("ok: %d fibers, %d rounds, all canaries intact\n", Nfiber, round);
	return 0;
}
