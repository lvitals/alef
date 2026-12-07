/*
 * <alef.h> provides locks as abstract data types (see
 * samples/11_adt.l):
 *
 *   QLock   blocking mutual exclusion. A thread contending for a held
 *           QLock is suspended, so QLocks synchronize both processes
 *           and the tasks of one process (control passes to another
 *           ready task while one waits).
 *   Lock    a spin lock: cheap, but a contending thread busy-waits,
 *           so it can't be used between tasks of the same process
 *           (the holder would never get to run). Seldom needed.
 *   Ref     a Lock-protected reference count.
 *
 * `canlock` claims a free lock and returns 1, or returns 0 without
 * blocking if it's held. Storage from alloc (or zeroed globals, as
 * here) is an unlocked, ready-to-use lock.
 */
#include <alef.h>

aggr Account {
	QLock;			/* unnamed: a.lock() works via promotion */
	int	balance;
};

Account	acct;
Lock	spin;
int	spun;
Ref	refs;

void
depositor(chan(int) done, int n)
{
	int i;

	for(i = 0; i < n; i++) {
		acct.lock();
		acct.balance += 10;
		acct.unlock();

		spin.lock();
		spun++;
		spin.unlock();
	}
	refs.dec();
	done <-= 1;
	terminate(nil);
}

void
holder(chan(int) held, chan(int) release)
{
	acct.lock();
	held <-= 1;		/* tell main the lock is held... */
	<-release;		/* ...and keep it until main says so */
	acct.unlock();
	held <-= 1;
}

void
main(void)
{
	chan(int) done, held, release;
	int i;

	alloc done, held, release;

	/* canlock never blocks: it reports whether a claim succeeded */
	task holder(held, release);
	<-held;
	print("canlock while held: %d\n", acct.canlock());
	release <-= 1;
	<-held;
	print("canlock once free: %d\n", acct.canlock());
	acct.unlock();

	for(i = 0; i < 3; i++) {
		refs.inc();
		proc depositor(done, 1000);
	}
	for(i = 0; i < 3; i++)
		<-done;

	print("balance = %d\n", acct.balance);
	print("spun = %d\n", spun);
	print("refs = %d\n", refs.ref());
}
