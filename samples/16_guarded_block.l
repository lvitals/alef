/*
 * A guarded block - an opening brace preceded by `!`, as in `!{ ... }`
 * - lets only one thread execute its statements at a time: a thread
 * reaching the block while another is inside waits until that one
 * leaves. It's the compiler's syntax for a critical section, with no
 * explicit lock variable. Putting `!` before a function's opening
 * brace guards the whole function body.
 *
 * Control must always reach the closing brace: the compiler keeps
 * jumps inside the block, but a called function that never returns
 * (terminate, say) would leave the block held forever.
 */
#include <alef.h>

enum { NPROC = 4, NITER = 1000 };

int	counter;
int	entries[NPROC*NITER];
int	nentries;

void
append(int v)
!{
	entries[nentries++] = v;	/* the whole function is guarded */
}

void
worker(chan(int) done, int id)
{
	int i, t;

	for(i = 0; i < NITER; i++) {
		!{
			/* read-modify-write that would race without the guard */
			t = counter;
			counter = t + 1;
		}
		append(id);
	}
	done <-= id;
	terminate(nil);
}

void
main(void)
{
	chan(int) done;
	int i, n[NPROC];

	alloc done;
	for(i = 0; i < NPROC; i++)
		proc worker(done, i);
	for(i = 0; i < NPROC; i++)
		<-done;

	print("counter = %d (want %d)\n", counter, NPROC*NITER);
	for(i = 0; i < NPROC; i++)
		n[i] = 0;
	for(i = 0; i < nentries; i++)
		n[entries[i]]++;
	print("entries = %d\n", nentries);
	for(i = 0; i < NPROC; i++)
		print("worker %d appended %d\n", i, n[i]);
}
