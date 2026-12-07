/*
 * The dynamic runtime's copy of libc/src/thread/alef_atomic.c: the same
 * entry points alef-cc lowers __atomic_* / __sync_* / _Atomic to, here on
 * the host compiler's own builtins.
 */
#include <stdint.h>

enum { Aadd, Asub, Aand, Aor, Axor, Anand };


uint64_t
__alef_atomic_load(volatile void *p, int size)
{
	switch(size) {
	case 1: return __atomic_load_n((volatile uint8_t *)p, __ATOMIC_SEQ_CST);
	case 2: return __atomic_load_n((volatile uint16_t *)p, __ATOMIC_SEQ_CST);
	case 4: return __atomic_load_n((volatile uint32_t *)p, __ATOMIC_SEQ_CST);
	}
	return __atomic_load_n((volatile uint64_t *)p, __ATOMIC_SEQ_CST);
}

uint64_t
__alef_atomic_xchg(volatile void *p, uint64_t v, int size)
{
	switch(size) {
	case 1: return __atomic_exchange_n((volatile uint8_t *)p, v, __ATOMIC_SEQ_CST);
	case 2: return __atomic_exchange_n((volatile uint16_t *)p, v, __ATOMIC_SEQ_CST);
	case 4: return __atomic_exchange_n((volatile uint32_t *)p, v, __ATOMIC_SEQ_CST);
	}
	return __atomic_exchange_n((volatile uint64_t *)p, v, __ATOMIC_SEQ_CST);
}

void
__alef_atomic_store(volatile void *p, uint64_t v, int size)
{
	__alef_atomic_xchg(p, v, size);
}

int
__alef_atomic_cas(volatile void *p, void *e, uint64_t d, int size)
{
	switch(size) {
	case 1: return __atomic_compare_exchange_n((volatile uint8_t *)p, (uint8_t *)e, d, 0,
			__ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
	case 2: return __atomic_compare_exchange_n((volatile uint16_t *)p, (uint16_t *)e, d, 0,
			__ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
	case 4: return __atomic_compare_exchange_n((volatile uint32_t *)p, (uint32_t *)e, d, 0,
			__ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
	}
	return __atomic_compare_exchange_n((volatile uint64_t *)p, (uint64_t *)e, d, 0,
		__ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}

#define FETCH(T) do { \
	volatile T *q = (volatile T *)p; \
	T old = __atomic_load_n(q, __ATOMIC_SEQ_CST), new; \
	do { \
		switch(op) { \
		case Aadd: new = old + (T)v; break; \
		case Asub: new = old - (T)v; break; \
		case Aand: new = old & (T)v; break; \
		case Aor: new = old | (T)v; break; \
		case Axor: new = old ^ (T)v; break; \
		default: new = ~(old & (T)v); break; \
		} \
	} while(!__atomic_compare_exchange_n(q, &old, new, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)); \
	return old; \
} while(0)

uint64_t
__alef_atomic_fetch(volatile void *p, uint64_t v, int op, int size)
{
	switch(size) {
	case 1: FETCH(uint8_t);
	case 2: FETCH(uint16_t);
	case 4: FETCH(uint32_t);
	}
	FETCH(uint64_t);
}

/*
 * ThreadSanitizer does not model a bare fence (and warns about one):
 * in that build a sequentially consistent read-modify-write of a
 * private word stands in - an equal barrier on every target this runs
 * on, and one it understands.
 */
#if defined(__SANITIZE_THREAD__)
#define ALEF_TSAN 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define ALEF_TSAN 1
#endif
#endif

void
__alef_atomic_fence(void)
{
#ifdef ALEF_TSAN
	static int fenceword;

	__atomic_fetch_add(&fenceword, 0, __ATOMIC_SEQ_CST);
#else
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
}
