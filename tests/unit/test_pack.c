/*
 * pack.c: the marshalling functions for channels carried over the
 * network (c.connect()/c.announce(), the original's network channels).
 * The front end generates an ALEFpack/ALEFupack pair for every type a
 * channel can carry, and for every type reachable from those (members,
 * pointees, arrays); this checks they are generated, type-check, and
 * that a type is exported once however often it is reached. (The
 * runtime has no network channels, so nothing here is linked.)
 */
#include "fe_harness.h"


typedef struct Pack Pack;
struct Pack
{
	ulong	sig;
	int	state;
	Pack*	hash;
	Type*	t;
};

/* pack.c's worklist (NPHASH buckets of Pack) */
extern Pack *packhash[];

static void
count(void)
{
	Pack *p;
	int i, n;

	n = 0;
	for(i = 0; i < NPHASH; i++)
		for(p = packhash[i]; p != nil; p = p->hash)
			n++;
	fe_say("packed %d\n", n);
}

int
main(void)
{
	accepts("void main(void) { chan(int) c; alloc c; c.connect(\"net!host!1\"); }\n",
		"a network channel of int");
	accepts("aggr P { int x; byte *s; int a[3]; };\nvoid main(void) { chan(P) c; alloc c; c.announce(\"net!*!1\"); }\n",
		"a network channel of an aggregate with a pointer and an array");
	accepts("aggr N { int v; N *next; };\nvoid main(void) { chan(N) c; alloc c; c.connect(\"x\"); }\n",
		"a self-referencing type terminates");
	accepts("aggr A { int v; };\naggr B { A a; A *p; };\nvoid main(void) { chan(B, A) c; alloc c; c.connect(\"x\"); }\n",
		"a variant network channel");
	refuses("void main(void) { chan(int) c; alloc c; c.frob(); }\n", "illegal channel operation",
		"only connect and announce");
	reports("aggr A { int v; };\naggr B { A a; A *p; };\nvoid main(void) { chan(B) c; chan(A) d; alloc c, d; c.connect(\"x\"); d.connect(\"y\"); }\n",
		count, "packed 2", "A and B recorded once each, however often A is reached");
	return fe_done("test_pack");
}
