/*
 * libalef, portable: usleep on a virtual clock. There is no timer to
 * read here, so time passes only while every task waits: a sleeper is
 * queued until its wake-up time, and when nothing else can run the
 * clock jumps to the earliest one. The other tasks keep running while
 * one sleeps, as with a real clock.
 */
#include "rt.h"


typedef struct Sleeper Sleeper;
struct Sleeper
{
	unsigned long	when;	/* microseconds of virtual time */
	Task	*task;
	Sleeper	*next;
};

static unsigned long	now;
static Sleeper	*sleepers;	/* by wake-up time */

/* the entry points (at the end) */
int	usleep(unsigned usec);

static int
wake(void)
{
	Sleeper *s;

	if((s = sleepers) == 0)
		return 0;
	now = s->when;
	while((s = sleepers) != 0 && s->when == now) {
		sleepers = s->next;
		__alef_ready(s->task);
	}
	return 1;
}

static int
usleep0(unsigned usec)
{
	Sleeper s, **p;

	__alef_idle = wake;
	s.when = now + usec;
	s.task = __alef_self();
	for(p = &sleepers; *p != 0 && (*p)->when <= s.when; p = &(*p)->next)
		;
	s.next = *p;
	*p = &s;
	__alef_block();
	return 0;
}

/* the entry points, each inside the runtime's critical section (rt.h) */

int
usleep(unsigned usec)
{
	int res;

	__alef_csenter();
	res = usleep0(usec);
	__alef_csleave();
	return res;
}
