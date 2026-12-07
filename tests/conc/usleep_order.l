/*
 * usleep between procs: each sleeper wakes in the order of its delay,
 * and the others keep running while one sleeps.
 */
#include <alef.h>

int	usleep(uint);

void
w(int id, int ms, chan(int) done)
{
	usleep(ms*1000);
	print("w%d after %d\n", id, ms);
	done <-= id;
}

void
main(void)
{
	chan(int) done;
	int first;

	alloc done;
	proc w(1, 30, done);
	proc w(2, 10, done);
	proc w(3, 20, done);
	first = <-done;
	<-done;
	<-done;
	print("first %d\n", first);
}
