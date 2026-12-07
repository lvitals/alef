/*
 * type2.c: channels (send, receive, can-send/receive, variant
 * protocols), alloc/unalloc, `:=`, the polymorphic type's shape, and
 * the conversions around them.
 */
#include "fe_harness.h"

static void
polybytes(void)
{
	fe_say("poly %d", builtype[TPOLY]->size);
}

static void
channels(void)
{
	accepts("void main(void) { chan(int) c; int v; alloc c; c <-= 1; v = <-c; unalloc c; }\n",
		"send and receive");
	refuses("void main(void) { chan(int) c; alloc c; c <-= \"str\"; }\n", nil,
		"sending the wrong type");
	refuses("void main(void) { int x; x <-= 1; }\n", "channel", "sending on a non-channel");
	accepts("aggr P { int x; };\nvoid main(void) { chan(P) c; P p; alloc c; c <-= p; p = <-c; }\n",
		"aggregates by value on a channel");
	accepts("void main(void) { chan(int)[2] c; int ok; alloc c; ok = c?; ok = ?c; }\n",
		"can-send and can-receive");
	accepts("void main(void) { chan(int, byte*) c; int i; byte *s; alloc c; alt { case i = <-c: break; case s = <-c: break; } }\n",
		"variant channel demultiplexed by alt");
	refuses("void main(void) { chan(int, byte*) c; int i; alloc c; alt { case i = <-c: break; } }\n",
		"non exhaustive", "a variant alt must cover every type");
	refuses("void main(void) { chan(int, byte*) c; int i; alloc c; i = <-c; }\n", "alt",
		"a variant receive only in an alt");
	accepts("void main(void) { chan(chan(int)) cc; chan(int) c; alloc cc, c; cc <-= c; c = <-cc; }\n",
		"channels of channels");
	accepts("void main(void) { chan(int) a, b; alloc a; b = a; if(a == b) b = nil; }\n",
		"channel assignment and comparison");
	refuses("void main(void) { chan(int) a, b; alloc a, b; if(a < b) a = b; }\n", nil,
		"channels only compare for equality");
}

static void
allocs(void)
{
	accepts("aggr P { int x; };\nvoid main(void) { int *ip; P *pp; chan(int) c; alloc ip, pp, c; unalloc ip, pp, c; }\n",
		"alloc and unalloc of pointers and channels");
	refuses("void main(void) { int x; alloc x; }\n", nil, "alloc of a non-pointer");
	refuses("void main(void) { int x; unalloc x; }\n", nil, "unalloc of a non-pointer");
}

static void
poly(void)
{
	accepts("typedef P;\nvoid main(void) { P a, b; a = (alloc P)1; b = a; b := (alloc P)2; b = zerox a; }\n",
		"polymorphic box, share, value copy, zerox");
	refuses("typedef P;\ntypedef Q;\nvoid main(void) { P a; Q b; a = (alloc P)1; b = (alloc Q)1; a := b; }\n",
		nil, ":= between different polymorphic types");
	reports("void main(void) { }\n", polybytes, "poly 16",
		"a polymorphic value is 16 bytes: pointer, signature, size");
}

int
main(void)
{
	channels();
	allocs();
	poly();
	return fe_done("test_type2");
}
