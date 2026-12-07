/*
 * Stress: many tasks per proc parked on channels at once - half in a
 * plain receive, half in an alt over two channels - woken from other
 * procs, over and over. A parked task is off its proc's ready queue
 * and is put back by whichever thread changes its channel; a lost
 * wake-up hangs the run, a double one corrupts the sums.
 */
#include <alef.h>

enum { NHOST = 4, NTASK = 16, ROUNDS = 200 };

void
plain(chan(int) in, chan(int) out)
{
	int i;

	for(i = 0; i < ROUNDS; i++)
		out <-= <-in + 1;
}

void
alted(chan(int) a, chan(int) b, chan(int) out)
{
	int i, v;

	for(i = 0; i < ROUNDS; i++) {
		alt {
		case v = <-a:
			break;
		case v = <-b:
			break;
		}
		out <-= v + 1;
	}
}

void
host(chan(int) in, chan(int) a, chan(int) b, chan(int) out)
{
	int i;

	for(i = 0; i < NTASK; i++)
		if(i & 1)
			task alted(a, b, out);
		else
			task plain(in, out);
}

void
feeder(chan(int) c, int n)
{
	int i;

	for(i = 0; i < n; i++)
		c <-= i;
}

void
main(void)
{
	chan(int) in, a, b, out;
	int i, n, half, ha;
	lint sum, want;

	alloc in, a, b, out;
	for(i = 0; i < NHOST; i++)
		proc host(in, a, b, out);
	n = NHOST*NTASK*ROUNDS;
	half = NHOST*(NTASK/2)*ROUNDS;	/* reads by the alted tasks, from a or b */
	ha = half/2;
	proc feeder(in, n - half);
	proc feeder(a, ha);
	proc feeder(b, half - ha);
	sum = 0;
	for(i = 0; i < n; i++)
		sum += <-out;
	want = (lint)(n-half)*(n-half-1)/2 + (lint)ha*(ha-1)/2 +
		(lint)(half-ha)*(half-ha-1)/2 + n;
	print("sum ok %d\n", sum == want);
}
