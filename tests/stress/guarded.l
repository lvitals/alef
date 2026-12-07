/*
 * Stress: every guarded form under contention - a `!{ }` block, a
 * guarded function body, `switch e !{ }` and `alt !{ }` - each
 * protecting its own read-modify-write, which would lose updates
 * without the guard.
 */
#include <alef.h>

enum { NPROC = 8, PER = 3000 };

int	blk, fn, sw, al;

void
bumpfn(void)
!{
	int t;

	t = fn;
	fn = t + 1;
}

void
worker(chan(int)[1] tick, chan(int) done)
{
	int i, t;

	for(i = 0; i < PER; i++) {
		!{
			t = blk;
			blk = t + 1;
		}
		bumpfn();
		switch i & 1 !{
		case 0:
			t = sw;
			sw = t + 1;
			break;
		default:
			t = sw;
			sw = t + 1;
			break;
		}
		tick <-= 1;
		alt !{
		case <-tick:
			t = al;
			al = t + 1;
			break;
		}
	}
	done <-= 1;
}

void
main(void)
{
	chan(int)[1] tick;
	chan(int) done;
	int i;

	alloc tick, done;
	for(i = 0; i < NPROC; i++)
		proc worker(tick, done);
	for(i = 0; i < NPROC; i++)
		<-done;
	print("block %d func %d switch %d alt %d (want %d)\n", blk, fn, sw, al, NPROC*PER);
}
