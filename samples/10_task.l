/*
 * `task` starts a new thread of execution exactly like `proc`, except
 * tasks are cooperatively scheduled *within* the calling process
 * instead of preemptively scheduled as a new process: starting a
 * task immediately transfers control to it, and it runs until it
 * blocks on a channel/lock or terminates, at which point control
 * returns to another runnable task in the same process. Tasks are
 * cheaper than processes and share the process's address space and
 * open files unconditionally.
 */
#include <alef.h>

void
worker(chan(int) done, int id)
{
	print("worker %d running\n", id);
	done <-= id;			/* yields control back to main */
	terminate(nil);
}

void
main(void)
{
	chan(int) done;
	int i, id;

	alloc done;
	for(i = 0; i < 3; i++)
		task worker(done, i);	/* each task runs to its first block */

	for(i = 0; i < 3; i++) {
		id = <-done;
		print("worker %d finished\n", id);
	}
}
