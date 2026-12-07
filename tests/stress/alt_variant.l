/*
 * Stress: a variant-protocol channel, chan(int, byte*), written by
 * several procs with both types interleaved and demultiplexed by alt
 * in several receivers at once (per-value signatures in chan.c).
 */
#include <alef.h>

enum { NSEND = 4, NRECV = 3, PER = 1500 };

typedef chan(int, byte*) Mix;

void
sender(Mix c, chan(int) done)
{
	int i;

	for(i = 1; i <= PER; i++) {
		c <-= i;
		c <-= "x";
	}
	done <-= 1;
}

void
receiver(Mix c, chan(int) stop, chan(tuple(lint, int)) res)
{
	int v, strs;
	byte *s;
	lint sum;

	sum = 0;
	strs = 0;
	for(;;) {
		alt {
		case v = <-c:
			sum += v;
			break;
		case s = <-c:
			if(s[0] == 'x')
				strs++;
			break;
		case <-stop:
			res <-= (sum, strs);
			return;
		}
	}
}

void
main(void)
{
	Mix c;
	chan(int) done, stop;
	chan(tuple(lint, int)) res;
	int i, strs, ts;
	lint sum, tsum;

	alloc c, done, stop, res;
	for(i = 0; i < NRECV; i++)
		proc receiver(c, stop, res);
	for(i = 0; i < NSEND; i++)
		proc sender(c, done);
	for(i = 0; i < NSEND; i++)
		<-done;
	tsum = 0;
	ts = 0;
	for(i = 0; i < NRECV; i++) {
		stop <-= 1;
		(sum, strs) = <-res;
		tsum += sum;
		ts += strs;
	}
	print("ints ok %d strings %d\n", tsum == (lint)NSEND*PER*(PER+1)/2, ts);
}
