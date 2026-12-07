/*
 * Channels are a data type like any other, within limits: they can't
 * be initialized at compile time (only alloc creates one), and they
 * can only be compared for equality. They can be assigned, passed,
 * sent on other channels, stored in arrays (each element allocated on
 * its own), and are operands of sizeof, & and *.
 *
 * Anything but an array or a function can be sent, by value. A large
 * structure is cheaper sent by address (shared memory between the
 * threads is then assumed); an array travels wrapped in an aggr.
 */
#include <alef.h>

aggr Vec {
	int	v[4];
};

void
server(chan(chan(int)) reqs)
{
	chan(int) c;
	int i;

	/* each request is the client's own reply channel */
	for(i = 1; i <= 2; i++) {
		c = <-reqs;
		c <-= i*100;
	}
}

void
sendvec(chan(Vec) c, Vec v)
{
	c <-= v;
}

void
sendptr(chan(int*) c, int *p)
{
	c <-= p;
}

void
main(void)
{
	chan(int)[100] ch[2];		/* two asynchronous channels */
	chan(int) a, b, *pc;
	chan(chan(int)) reqs;
	chan(Vec) vc;
	chan(int*) ptrs;
	Vec v, w;
	int i, x, y, *p;

	alloc ch[0], ch[1];
	for(i = 0; i < 4; i++)
		ch[i%2] <-= i;
	for(i = 0; i < 2; i++) {
		x = <-ch[i];
		y = <-ch[i];
		print("ch[%d]: %d %d\n", i, x, y);
	}

	/* assignment and comparison */
	alloc a;
	b = a;
	print("a == b: %d\n", a == b);
	alloc b;
	print("a != b: %d\n", a != b);

	/* address-of, indirection, sizeof */
	pc = &a;
	print("*pc == a: %d\n", *pc == a);
	print("sizeof(chan) == sizeof a: %d\n", sizeof(chan(int)) == sizeof a);

	/* a channel sent on a channel: the reply path travels in the message */
	alloc reqs;
	proc server(reqs);
	reqs <-= a;
	print("reply on a: %d\n", <-a);
	reqs <-= b;
	print("reply on b: %d\n", <-b);

	/* an array wrapped in an aggr goes by value... */
	alloc vc;
	for(i = 0; i < 4; i++)
		v.v[i] = i*i;
	proc sendvec(vc, v);
	w = <-vc;
	print("vec: %d %d %d %d\n", w.v[0], w.v[1], w.v[2], w.v[3]);

	/* ...while a pointer shares the data it points at */
	alloc ptrs;
	x = 1;
	proc sendptr(ptrs, &x);
	p = <-ptrs;
	*p = 42;
	print("x = %d\n", x);

	unalloc ch[0], ch[1], a, b, reqs, vc, ptrs;
}
