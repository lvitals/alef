/*
 * calloc and realloc over heap.c's malloc/free: a member of their own,
 * so a program that only allocates and frees does not carry them.
 */
#include "heap.h"


/* the entry points (at the end) */
void*	calloc(size_t n, size_t size);
void*	realloc(void *v, size_t n);

static void*
calloc0(size_t n, size_t size)
{
	char *p, *e;

	if(size != 0 && n > (size_t)-1 / size)
		return 0;
	p = malloc(n * size);
	if(p != 0)
		for(e = p + n * size; e > p; )
			*--e = 0;
	return p;
}

/* a block grows by moving: what fits stays where it is */
static void*
realloc0(void *v, size_t n)
{
	Block *b;
	char *p, *s, *d;
	size_t have;

	if(v == 0)
		return malloc(n);
	if(n == 0) {
		free(v);
		return 0;
	}
	b = (Block*)((char*)v - sizeof(Block));
	have = b->size - sizeof(Block);
	if(n <= have)
		return v;
	p = malloc(n);
	if(p == 0)
		return 0;
	for(s = v, d = p; have > 0; have--)
		*d++ = *s++;
	free(v);
	return p;
}

/* the entry points, each inside the runtime's critical section (rt.h) */

void*
calloc(size_t n, size_t size)
{
	void* res;

	__alef_csenter();
	res = calloc0(n, size);
	__alef_csleave();
	return res;
}

void*
realloc(void *v, size_t n)
{
	void* res;

	__alef_csenter();
	res = realloc0(v, n);
	__alef_csleave();
	return res;
}
