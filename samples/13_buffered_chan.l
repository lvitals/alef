/*
 * Asynchronous (buffered) channels: appending a capacity `[N]` to a
 * channel declaration (users_guide.md's "asynchronous channel") turns it into
 * a bounded queue of N messages instead of a synchronous rendezvous
 * (samples/08_proc_chan.l's plain `chan(int) c`, capacity 0). A send
 * succeeds immediately as long as the queue isn't full; a receive
 * succeeds immediately as long as it isn't empty - only a full
 * queue blocks a sender, only an empty one blocks a receiver.
 * `?c`/`c?` (can-receive/can-send) let code check readiness without
 * blocking (see `alt`, samples/09_alt.l, for a race-free use of the
 * same idea across several channels at once).
 */
#include <alef.h>

void
main(void)
{
	chan(int)[3] c;
	int i, v;

	alloc c;

	/* Fill to capacity: none of these three sends may block, since
	 * each one finds room. */
	for(i = 0; i < 3; i++)
		c <-= i;
	print("can-send once full: %d\n", c?);

	/* One receive frees a slot (FIFO: the oldest value, 0, comes
	 * back first), then one more send wraps the 3-slot ring buffer
	 * around to its start. */
	v = <-c;
	print("recv %d\n", v);
	c <-= 3;

	for(i = 0; i < 3; i++) {
		v = <-c;
		print("recv %d\n", v);
	}
	print("can-recv once empty: %d\n", ?c);

	terminate(nil);
}
