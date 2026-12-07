/*
 * `proc` starts a new, preemptively-scheduled process at a function;
 * `chan(T)` declares a channel that transports only values of type T
 * (unlike a pipe, which is typeless). Channels aren't allocated when
 * declared - `alloc` sets one up, just as it does for a pointer (see
 * samples/03_pointers.l). `<-=` sends, unary `<-` receives; both
 * block until the other end of the channel is ready, so a send/
 * receive pair is also a synchronization point between the two
 * threads of execution.
 */
#include <alef.h>

void
producer(chan(int) c, int n)
{
	int i;

	for(i = 0; i < n; i++)
		c <-= i*i;		/* send: blocks until main receives */
	terminate(nil);
}

void
main(void)
{
	chan(int) c;
	int i, v;

	alloc c;
	proc producer(c, 5);		/* starts concurrently with main */

	for(i = 0; i < 5; i++) {
		v = <-c;		/* receive: blocks until producer sends */
		print("received %d\n", v);
	}
}
