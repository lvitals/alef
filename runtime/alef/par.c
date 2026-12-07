/*
 * libalef, portable: par - every arm but the last on a task of its
 * own, the last on the entering task, then the join.
 */
#include "rt.h"


typedef struct Par Par;
struct Par
{
	int	left;		/* arms still running */
	Task	*waiter;	/* the entering task, when it waits */
};

typedef struct Arm Arm;
struct Arm
{
	void	(*fn)(void*);
	void	*frame;
	Par	*par;
};

/* the entry points (at the end) */
void	ALEF_par(void (**fns)(void*), int n, void *frame);

static void
armmain(void *v)
{
	Arm *a = v;
	Par *p = a->par;

	a->fn(a->frame);
	free(a);
	if(--p->left == 0 && p->waiter)
		__alef_ready(p->waiter);
}

static void
ALEF_par0(void (**fns)(void*), int n, void *frame)
{
	Par p;
	Arm *a;
	int i;

	if(n <= 0)
		return;
	p.left = n - 1;
	p.waiter = 0;
	for(i = 0; i < n - 1; i++) {
		a = __alef_alloc(sizeof(Arm));
		a->fn = fns[i];
		a->frame = frame;
		a->par = &p;
		__alef_spawn(armmain, a);
	}
	fns[n - 1](frame);
	while(p.left > 0) {
		p.waiter = __alef_self();
		__alef_block();
	}
}

/* the entry points, each inside the runtime's critical section (rt.h) */

void
ALEF_par(void (**fns)(void*), int n, void *frame)
{
	__alef_csenter();
	ALEF_par0(fns, n, frame);
	__alef_csleave();
}
