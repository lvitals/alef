/*
 * H2: getcontext/makecontext/swapcontext/setcontext in the Alef libc
 * (x86_64). Exercises a cooperative stack switch: makecontext runs
 * on a fresh stack, returns into uc_link, and swapcontext round-trips.
 */
#define _GNU_SOURCE
#include <ucontext.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static volatile int hit;
static ucontext_t main_uc, worker_uc;
static unsigned char stack[64 * 1024];

static void
worker(int a, int b)
{
	hit = a + b;
	/* return → __alef_ctx_start → setcontext(uc_link) → main_uc */
}

int
main(void)
{
	ucontext_t tmp;
	int ok;

	memset(stack, 0xA5, sizeof stack);
	if(getcontext(&worker_uc) != 0)
		return 2;
	worker_uc.uc_stack.ss_sp = stack;
	worker_uc.uc_stack.ss_size = sizeof stack;
	worker_uc.uc_link = &main_uc;
	makecontext(&worker_uc, (void (*)())worker, 2, 20, 22);

	hit = 0;
	if(swapcontext(&main_uc, &worker_uc) != 0)
		return 3;
	ok = (hit == 42);

	/* swapcontext again with a getcontext/setcontext pair on the same stack */
	hit = 0;
	if(getcontext(&tmp) != 0)
		return 4;
	if(hit == 0){
		hit = 1;
		if(setcontext(&tmp) != 0)
			return 5;
		return 6;	/* unreachable after setcontext */
	}
	ok &= (hit == 1);

	printf("ucontext hit=%d ok=%d\n", hit, ok);
	return ok ? 0 : 1;
}
