/*
 * Grammar coverage (reference manual, section 8): `switch e !{ ... }`: the whole selection is one critical section (cbody: ! { clist }) - contended by four procs.
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
enum { NPROC = 4, NITER = 20000 };
int	counter;
int	odd;

void
worker(chan(int) done)
{
	int i, t;

	for(i = 0; i < NITER; i++)
		switch i&1 !{		/* the whole selection is one critical section */
		case 0:
			t = counter;
			counter = t + 1;
			break;
		default:
			t = odd;
			odd = t + 1;
			break;
		}
	done <-= 1;
}

void
main(void)
{
	chan(int) done;
	int i;

	alloc done;
	for(i = 0; i < NPROC; i++)
		proc worker(done);
	for(i = 0; i < NPROC; i++)
		<-done;
	print("%d %d\n", counter, odd);
}
