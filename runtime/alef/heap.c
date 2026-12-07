/*
 * malloc/free for targets without a C library's allocator: first fit
 * over the region __alef_heapinit() names, freed blocks coalesced with
 * their neighbours. Used by libalef (stacks, channels, alt waiters, the
 * proc/task argument blocks), by Alef's own alloc/unalloc and, on the
 * Z80 family, by the C library (with calloc/realloc, alloc2.c).
 */
#include "heap.h"


void	__alef_heapinit(char **base, char **limit);

static Block	*freelist;
static int	inited;

/* the entry points (at the end) */
void*	malloc(size_t n);
void	free(void *v);

static void
heapinit(void)
{
	char *base, *limit;

	__alef_heapinit(&base, &limit);
	/* aligned by the address's low bits: no arithmetic wider than int */
	base += (Align - ((unsigned)base & (Align - 1))) & (Align - 1);
	inited = 1;
	if(limit <= base || (size_t)(limit - base) < 2 * sizeof(Block))
		return;
	freelist = (Block*)base;
	freelist->size = (size_t)(limit - base) & ~(size_t)(Align - 1);
	freelist->next = 0;
}

static void*
malloc0(size_t n)
{
	Block **p, *b, *rest;
	size_t need;

	if(!inited)
		heapinit();
	need = (n + sizeof(Block) + Align - 1) & ~(size_t)(Align - 1);
	if(need < n)
		return 0;
	for(p = &freelist; (b = *p) != 0; p = &b->next) {
		if(b->size < need)
			continue;
		if(b->size - need >= sizeof(Block) + Align) {
			rest = (Block*)((char*)b + need);
			rest->size = b->size - need;
			rest->next = b->next;
			b->size = need;
			*p = rest;
		} else
			*p = b->next;
		return (char*)b + sizeof(Block);
	}
	return 0;
}

static void
free0(void *v)
{
	Block *b, *q, *prev;

	if(v == 0)
		return;
	b = (Block*)((char*)v - sizeof(Block));
	prev = 0;
	for(q = freelist; q != 0 && q < b; q = q->next)
		prev = q;
	b->next = q;
	if(prev)
		prev->next = b;
	else
		freelist = b;
	/* with the next block, then the previous one */
	if(q != 0 && (char*)b + b->size == (char*)q) {
		b->size += q->size;
		b->next = q->next;
	}
	if(prev != 0 && (char*)prev + prev->size == (char*)b) {
		prev->size += b->size;
		prev->next = b->next;
	}
}

/* the entry points, each inside the runtime's critical section (rt.h) */

void*
malloc(size_t n)
{
	void* res;

	__alef_csenter();
	res = malloc0(n);
	__alef_csleave();
	return res;
}

void
free(void *v)
{
	__alef_csenter();
	free0(v);
	__alef_csleave();
}
