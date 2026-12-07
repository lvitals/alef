/* C11 atomics against the Alef libc: its <stdatomic.h> (libc/include)
 * and __alef_atomic_* helpers (src/thread/alef_atomic.c). Same program
 * as tests/c99/c11-atomics.c: _Atomic op=/++/=, __atomic_*, __sync_*,
 * atomic_flag, four threads racing on shared counters. */
#include <stdatomic.h>
#include <pthread.h>
#include <stdio.h>

enum { NT = 4, N = 20000 };

static atomic_int a;
static _Atomic long b;
static long c;
static unsigned short d;
static atomic_flag lk = ATOMIC_FLAG_INIT;
static long guarded;

static void *
work(void *arg)
{
	int i;

	(void)arg;
	for(i = 0; i < N; i++) {
		atomic_fetch_add(&a, 1);
		b++;
		b += 2;
		__sync_fetch_and_add(&c, 3);
		__atomic_add_fetch(&d, 1, __ATOMIC_RELAXED);
		while(atomic_flag_test_and_set(&lk))
			;
		guarded++;
		atomic_flag_clear(&lk);
	}
	return 0;
}

int
main(void)
{
	pthread_t t[NT];
	int i, e, ok, x;
	long *p, arr[4], *_Atomic ap;
	unsigned char u;

	for(i = 0; i < NT; i++)
		pthread_create(&t[i], 0, work, 0);
	for(i = 0; i < NT; i++)
		pthread_join(t[i], 0);
	printf("a=%d b=%ld c=%ld d=%u guarded=%ld\n", atomic_load(&a), (long)b, c, d, guarded);
	ok = atomic_load(&a) == NT*N && b == 3L*NT*N && c == 3L*NT*N &&
		d == (unsigned short)(NT*N) && guarded == (long)NT*N;

	/* compare-exchange, exchange, fetch ops and their results */
	atomic_store(&a, 5);
	e = 4;
	x = atomic_compare_exchange_strong(&a, &e, 9);	/* fails, e = 5 */
	ok &= !x && e == 5;
	x = atomic_compare_exchange_strong(&a, &e, 9);
	ok &= x && atomic_load(&a) == 9;
	ok &= atomic_exchange(&a, 1) == 9 && a == 1;
	ok &= atomic_fetch_or(&a, 6) == 1 && a == 7;
	ok &= atomic_fetch_and(&a, 3) == 7 && a == 3;
	ok &= atomic_fetch_xor(&a, 1) == 3 && a == 2;
	ok &= __atomic_sub_fetch(&a, 5, __ATOMIC_SEQ_CST) == -3;
	ok &= __atomic_nand_fetch(&a, 1, __ATOMIC_SEQ_CST) == ~(-3 & 1);
	ok &= __sync_val_compare_and_swap(&c, 0, 1) == 3L*NT*N;
	ok &= __sync_bool_compare_and_swap(&c, 3L*NT*N, 7) && c == 7;
	ok &= __sync_lock_test_and_set(&c, 8) == 7;
	__sync_lock_release(&c);
	__sync_synchronize();
	ok &= c == 0;
	u = 250;
	ok &= __atomic_fetch_add(&u, 10, __ATOMIC_SEQ_CST) == 250 && u == 4;	/* wraps at 8 bits */

	/* atomic pointers: arithmetic in elements */
	ap = arr;
	ap++;
	ap += 2;
	p = __atomic_load_n(&ap, __ATOMIC_ACQUIRE);
	ok &= p == &arr[3];
	ok &= __atomic_fetch_sub(&ap, sizeof(long), __ATOMIC_SEQ_CST) == &arr[3] && ap == &arr[2];

	/* the value of an atomic assignment */
	x = (a = 11) + 1;
	ok &= x == 12 && a == 11;
	ok &= __atomic_always_lock_free(sizeof(long), 0) && atomic_is_lock_free(&b);
	printf("%s\n", ok ? "ok" : "FAIL");
	return !ok;
}
