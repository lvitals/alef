/*
 * Stress: alt with send and receive cases mixed, many procs selecting
 * over the same pair of channels at once (alt.c's poll loop against
 * chan.c's trysend/tryrecv and the blocking send/recv of other procs).
 */
#include <alef.h>

enum { NWORK = 6, PER = 1500 };

/* Each worker moves PER values from `in` to `out`, but through an alt
 * that is also ready to take extra work from `side`. */
void
worker(chan(int) in, chan(int) side, chan(int) out, chan(int) done)
{
	int v, moved;

	moved = 0;
	while(moved < PER) {
		alt {
		case v = <-in:
			out <-= v;
			moved++;
			break;
		case v = <-side:
			out <-= v;
			moved++;
			break;
		}
	}
	done <-= 1;
}

void
feeder(chan(int) c, int base, int n)
{
	int i;

	for(i = 0; i < n; i++)
		c <-= base + i;
}

/* A sink that alternately receives and offers to send an ack, so sends
 * appear as alt cases too. */
void
sink(chan(int) out, chan(int) ack, int n, chan(lint) res)
{
	int i, v;
	lint sum;

	sum = 0;
	for(i = 0; i < n; ) {
		alt {
		case v = <-out:
			sum += v;
			i++;
			break;
		case ack <-= i:		/* a send case, taken by acker's alt */
			break;
		}
	}
	res <-= sum;
}

void
acker(chan(int) ack, chan(int) stop)
{
	for(;;) {
		alt {
		case <-ack:
			break;
		case <-stop:
			return;
		}
	}
}

void
main(void)
{
	chan(int) in, side, out, done, ack, stop;
	chan(lint) res;
	int i, total;
	lint sum, want;

	alloc in, side, out, done, ack, stop, res;
	total = NWORK*PER;
	proc sink(out, ack, total, res);
	proc acker(ack, stop);
	for(i = 0; i < NWORK; i++)
		proc worker(in, side, out, done);
	proc feeder(in, 1, total/2);
	proc feeder(side, total/2 + 1, total - total/2);
	for(i = 0; i < NWORK; i++)
		<-done;
	sum = <-res;
	stop <-= 1;
	want = (lint)total*(total+1)/2;
	print("sum ok %d\n", sum == want);
}
