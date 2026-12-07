/*
 * Stress: the users_guide's polling idiom - `?c` / `c?` tests plus an
 * alt over an always-full asynchronous channel - run by several
 * receivers competing for the same input, so a `?c` that says yes can
 * be beaten to the value (which the idiom must survive).
 */
#include <alef.h>

enum { NRECV = 4, N = 4000 };

void
producer(chan(int) c)
{
	int i;

	for(i = 1; i <= N; i++)
		c <-= i;
}

void
poller(chan(int) c, chan(int) stop, chan(tuple(lint, int)) res)
{
	chan(int)[1] dummy;
	int v, got;
	lint sum;

	alloc dummy;
	dummy <-= 1;
	sum = 0;
	got = 0;
	for(;;) {
		while(?c)
			alt {
			case v = <-c:
				sum += v;
				got++;
				break 2;
			case <-dummy:
				dummy <-= 1;	/* someone else took it: poll again */
				break;
			}
		if(?stop) {
			<-stop;
			res <-= (sum, got);
			return;
		}
		if(dummy?)		/* never: dummy stays full */
			print("dummy not full\n");
	}
}

void
main(void)
{
	chan(int) c, stop;
	chan(tuple(lint, int)) res;
	int i, got, tg;
	lint sum, ts;

	alloc c, stop, res;
	for(i = 0; i < NRECV; i++)
		proc poller(c, stop, res);
	producer(c);
	ts = 0;
	tg = 0;
	for(i = 0; i < NRECV; i++) {
		stop <-= 1;
		(sum, got) = <-res;
		ts += sum;
		tg += got;
	}
	print("count %d sum ok %d\n", tg, ts == (lint)N*(N+1)/2);
}
