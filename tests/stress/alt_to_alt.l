/*
 * Stress: both ends of a synchronous channel inside an alt - a send
 * case in one proc must be able to meet a receive case in another,
 * with neither side ever doing a plain blocking send or receive.
 */
#include <alef.h>

enum { N = 3000 };

void
sender(chan(int) c, chan(int) idle)
{
	int i;

	for(i = 1; i <= N; ) {
		alt {
		case c <-= i:
			i++;
			break;
		case <-idle:		/* never ready: only here to make it an alt */
			break;
		}
	}
}

void
main(void)
{
	chan(int) c, idle;
	int i, v;
	lint sum;

	alloc c, idle;
	proc sender(c, idle);
	sum = 0;
	for(i = 0; i < N; ) {
		alt {
		case v = <-c:
			sum += v;
			i++;
			break;
		case <-idle:
			break;
		}
	}
	print("sum ok %d\n", sum == (lint)N*(N+1)/2);
}
