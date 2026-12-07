/*
 * libalef par: fork/join for `par { s1; s2; … }`.
 * Each arm runs on its own pthread (true parallelism). Arms share the
 * caller's address space, so a shared frame pointer lets them read and
 * write the enclosing function's automatics. Arms must NOT call
 * terminate() — they return to the join.
 */
#include <u.h>
#include <libc.h>
#include <pthread.h>
#include <stdlib.h>
#include "alefrt.h"

typedef struct ParArm ParArm;
struct ParArm
{
	void	(*fn)(void*);
	void	*frame;
};

static void*
parstart(void *v)
{
	ParArm *a = v;
	void (*fn)(void*) = a->fn;
	void *frame = a->frame;

	free(a);
	fn(frame);
	return 0;
}

void
ALEF_par(void (**fns)(void*), int n, void *frame)
{
	pthread_t *tids;
	ParArm *a;
	int i, nchild;

	if(n <= 0)
		return;
	if(n == 1){
		fns[0](frame);
		return;
	}
	nchild = n - 1;
	tids = malloc(sizeof(pthread_t) * nchild);
	if(tids == nil)
		sysfatal("ALEF_par: out of memory");
	for(i = 0; i < nchild; i++){
		a = malloc(sizeof(ParArm));
		if(a == nil)
			sysfatal("ALEF_par: out of memory");
		a->fn = fns[i];
		a->frame = frame;
		if(pthread_create(&tids[i], 0, parstart, a) != 0)
			sysfatal("ALEF_par: pthread_create: %r");
	}
	/* last arm on the entering process (manual guarantee) */
	fns[n - 1](frame);
	for(i = 0; i < nchild; i++)
		pthread_join(tids[i], 0);
	free(tids);
}
