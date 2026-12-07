/*
 * `alloc p, q, ...` points each operand at fresh, zeroed storage the
 * size of the object it references - for pointers to basic types as
 * well as to aggregates, and it's the *only* way to create a channel.
 * Operands are evaluated left to right, so a later operand may use an
 * earlier one (`alloc c, (*c)[0]` would work). alloc never returns nil: a
 * failed allocation aborts the process with a check message.
 *
 * alloc only allocates one level of indirection: for a pointer to an
 * array of pointers, each element needs its own alloc afterwards.
 *
 * `unalloc` frees what alloc (or malloc) returned. On a channel it
 * first waits for pending operations on it to complete.
 */
#include <alef.h>

typedef byte *Ptrs[5];

aggr Node {
	int	val;
	Node	*next;
};

void
main(void)
{
	byte **p;
	int *ip;
	Ptrs *c;
	Node *list, *n;
	chan(int)[2] ch;
	int i;

	alloc p, ip, c;
	print("zeroed: %d %d\n", *p == nil, *ip);

	/* c itself first, then each of its five members: (*c)[i], since
	 * c[i] would index past c's single Ptrs */
	alloc (*c)[0], (*c)[1], (*c)[2], (*c)[3], (*c)[4];
	for(i = 0; i < 5; i++)
		*(*c)[i] = 'a'+i;
	for(i = 0; i < 5; i++)
		print("%c", *(*c)[i]);
	print("\n");
	for(i = 0; i < 5; i++)
		unalloc (*c)[i];
	unalloc p, ip, c;

	/* a linked list, one alloc per node */
	list = nil;
	for(i = 1; i <= 3; i++) {
		alloc n;
		n->val = i*10;
		n->next = list;
		list = n;
	}
	for(n = list; n != nil; n = n->next)
		print("node %d\n", n->val);
	while(list != nil) {
		n = list->next;
		unalloc list;
		list = n;
	}

	alloc ch;
	ch <-= 7;
	print("recv %d\n", <-ch);
	unalloc ch;
}
