/*
 * Alef-specific: the helpers alef-cc lowers GCC's __atomic_* / __sync_*
 * builtins and C11 _Atomic operations to (type.c atomicbuiltin()). One
 * entry point per operation, sized 1/2/4/8 bytes, all built on musl's own
 * compare-and-swap (atomic_arch.h): 8/4 bytes directly, 2/1 bytes through
 * a CAS on the aligned 32-bit word that contains them. Every operation is
 * sequentially consistent (lock-prefixed on x86_64).
 */
#include <stdint.h>
#include "atomic.h"

enum { Aadd, Asub, Aand, Aor, Axor, Anand };

static uint64_t
rd(volatile void *p, int size)
{
	switch(size) {
	case 1: return *(volatile uint8_t *)p;
	case 2: return *(volatile uint16_t *)p;
	case 4: return *(volatile uint32_t *)p;
	}
	return *(volatile uint64_t *)p;
}

/* CAS of `size` bytes at p: returns the old value */
static uint64_t
cas(volatile void *p, uint64_t old, uint64_t new, int size)
{
	volatile uint32_t *w;
	uint32_t cur, want, put;
	int sh;
	uint32_t mask;

	switch(size) {
	case 8:
		return (uint64_t)(uintptr_t)a_cas_p(p, (void *)(uintptr_t)old, (void *)(uintptr_t)new);
	case 4:
		return (uint32_t)a_cas((volatile int *)p, (int)old, (int)new);
	}
	/* 1/2 bytes: operate on the enclosing aligned word (little endian) */
	w = (volatile uint32_t *)((uintptr_t)p & ~(uintptr_t)3);
	sh = ((uintptr_t)p & 3) * 8;
	mask = (size == 1 ? 0xffu : 0xffffu) << sh;
	for(;;) {
		cur = *w;
		if(((cur & mask) >> sh) != old)
			return (cur & mask) >> sh;
		want = cur;
		put = (cur & ~mask) | (((uint32_t)new << sh) & mask);
		if((uint32_t)a_cas((volatile int *)w, (int)want, (int)put) == want)
			return old;
	}
}

uint64_t
__alef_atomic_load(volatile void *p, int size)
{
	uint64_t v;

	a_barrier();
	v = rd(p, size);
	a_barrier();
	return v;
}

uint64_t
__alef_atomic_xchg(volatile void *p, uint64_t v, int size)
{
	uint64_t old;

	for(;;) {
		old = rd(p, size);
		if(cas(p, old, v, size) == old)
			return old;
	}
}

void
__alef_atomic_store(volatile void *p, uint64_t v, int size)
{
	__alef_atomic_xchg(p, v, size);		/* xchg: a full barrier */
}

/* compare *p with *expected: equal -> *p = desired, 1; else *expected = *p, 0 */
int
__alef_atomic_cas(volatile void *p, void *expected, uint64_t desired, int size)
{
	uint64_t e, old;

	e = rd(expected, size);
	old = cas(p, e, desired, size);
	if(old == e)
		return 1;
	switch(size) {
	case 1: *(uint8_t *)expected = old; break;
	case 2: *(uint16_t *)expected = old; break;
	case 4: *(uint32_t *)expected = old; break;
	default: *(uint64_t *)expected = old; break;
	}
	return 0;
}

/* *p = *p op v; returns the OLD value */
uint64_t
__alef_atomic_fetch(volatile void *p, uint64_t v, int op, int size)
{
	uint64_t old, new;

	for(;;) {
		old = rd(p, size);
		switch(op) {
		case Aadd: new = old + v; break;
		case Asub: new = old - v; break;
		case Aand: new = old & v; break;
		case Aor: new = old | v; break;
		case Axor: new = old ^ v; break;
		default: new = ~(old & v); break;
		}
		if(cas(p, old, new, size) == old)
			return old;
	}
}

void
__alef_atomic_fence(void)
{
	int x = 0;

	a_swap(&x, 1);		/* a locked instruction: a full barrier */
}
