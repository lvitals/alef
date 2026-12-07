#include <alef.h>

/*
 * Plan 9's port/rwlock.l, except that the embedded Lock is the named
 * member `l` (<alef.h>): upstream relied on an unnamed `Lock;` member.
 */

void
RWlock.Rlock(RWlock *l)
{
	l->x.lock();
	l->l.lock();
	/*
	 * The first reader takes k for the group (the last one's Runlock
	 * releases it). This used to be a canlock() whose result was
	 * ignored: a reader slipping in while a writer still held k read
	 * without it, and its Runlock later released the writer's k.
	 * Holding x here, no writer is inside (Wlock keeps x, and Wunlock
	 * now releases k before x), so this never waits on a writer.
	 */
	if(l->readers++ == 0)
		l->k.lock();
	l->l.unlock();
	l->x.unlock();
}

void
RWlock.Runlock(RWlock *l)
{
	l->l.lock();
	if(--l->readers == 0)
		l->k.unlock();
	l->l.unlock();
}

void
RWlock.Wlock(RWlock *l)
{
	l->x.lock();
	l->k.lock();
}

void
RWlock.Wunlock(RWlock *l)
{
	l->k.unlock();		/* k before x: see Rlock */
	l->x.unlock();
}
