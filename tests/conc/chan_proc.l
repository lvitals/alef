/* expect: 42 */
/* A proc sends over an unbuffered channel; main receives. */
extern void exit(int);

void
worker(chan(int) c)
{
	c <-= 21;
}

void
main(void)
{
	chan(int) c;
	int v;

	alloc c;
	proc worker(c);
	v = <-c;
	exit(2 * v);
}
