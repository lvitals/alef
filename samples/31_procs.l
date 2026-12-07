/*
 * The rest of the process machinery: Rendez, ALEF_stack, ALEF_rflags,
 * and doprint.
 *
 * Rendez (reference manual, with QLock.lock the library call that can
 * switch tasks): sleep until woken, under a QLock the caller holds
 * around both calls - sleep releases it while asleep and takes it
 * back. Below, a one-slot mailbox: put() sleeps on `empty` while the
 * slot is taken, get() on `full` while it is empty. Producers are two
 * procs and two tasks of a third proc; all block the same way.
 *
 * ALEF_stack (users_guide.md, "Miscellaneous Features"): bytes of
 * stack for the procs and tasks created after it is set; 0 keeps the
 * defaults. deep() recurses through about 20 MB.
 *
 * ALEF_rflags: what a proc shares with its parent, in Plan 9 rfork
 * terms. A proc is a thread here - memory shared, never waited for -
 * which is the default, RFPROC|RFMEM|RFNOWAIT, and the only value
 * possible: a proc statement with any other stops the program with a
 * message rather than run it with the wrong semantics.
 *
 * doprint (the guide's `...` section): formats a function's own
 * variable arguments, handed on as `...`.
 */
#include <alef.h>

QLock	lk;
Rendez	full, empty;
int	slot, has;

void
put(int v)
{
	lk.lock();
	while(has)
		empty.sleep();
	slot = v;
	has = 1;
	full.wakeup();
	lk.unlock();
}

int
get(void)
{
	int v;

	lk.lock();
	while(!has)
		full.sleep();
	v = slot;
	has = 0;
	empty.wakeup();
	lk.unlock();
	return v;
}

void
producer(int base, int n, chan(int) done)
{
	int i;

	for(i = 0; i < n; i++)
		put(base + i);
	done <-= 1;
}

void
taskhost(chan(int) done)
{
	task producer(1000, 50, done);
	task producer(2000, 50, done);
}

int
depth(int n)
{
	byte pad[1024];

	pad[n % 1024] = 1;
	if(n == 0)
		return 0;
	return depth(n-1) + pad[n % 1024];
}

void
deep(chan(int) c)
{
	c <-= depth(20000);
}

void
warn(byte *fmt, ...)
{
	byte buf[128], *p;

	p = doprint(buf, buf+sizeof(buf), fmt, ...);
	*p = 0;
	print("warn: %s\n", buf);
}

void
main(void)
{
	chan(int) done;
	int i, sum;

	full.l = &lk;
	empty.l = &lk;
	alloc done;
	proc producer(0, 100, done);
	proc producer(100, 100, done);
	proc taskhost(done);
	sum = 0;
	for(i = 0; i < 300; i++)
		sum += get();
	for(i = 0; i < 4; i++)
		<-done;
	print("mailbox sum %d\n", sum);

	ALEF_stack = 64*1024*1024;
	proc deep(done);
	print("depth %d\n", <-done);
	ALEF_stack = 0;

	print("ALEF_rflags is the default: %d\n", ALEF_rflags == (RFPROC|RFMEM|RFNOWAIT));
	warn("%d of %s, %g", 3, "four", 5.5);
}
