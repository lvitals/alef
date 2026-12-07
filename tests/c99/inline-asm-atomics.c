/* The templates of musl's arch/x86_64/atomic_arch.h and pthread_arch.h, verbatim. */
typedef unsigned long uint64_t;
typedef unsigned long uintptr_t;
static inline int a_cas(volatile int *p, int t, int s)
{
	__asm__ __volatile__ (
		"lock ; cmpxchg %3, %1"
		: "=a"(t), "=m"(*p) : "a"(t), "r"(s) : "memory" );
	return t;
}
static inline int a_swap(volatile int *p, int v)
{
	__asm__ __volatile__(
		"xchg %0, %1"
		: "=r"(v), "=m"(*p) : "0"(v) : "memory" );
	return v;
}
static inline int a_fetch_add(volatile int *p, int v)
{
	__asm__ __volatile__(
		"lock ; xadd %0, %1"
		: "=r"(v), "=m"(*p) : "0"(v) : "memory" );
	return v;
}
static inline void a_and(volatile int *p, int v)
{
	__asm__ __volatile__(
		"lock ; and %1, %0"
		: "=m"(*p) : "r"(v) : "memory" );
}
static inline void a_or(volatile int *p, int v)
{
	__asm__ __volatile__(
		"lock ; or %1, %0"
		: "=m"(*p) : "r"(v) : "memory" );
}
static inline void a_inc(volatile int *p)
{
	__asm__ __volatile__(
		"lock ; incl %0"
		: "=m"(*p) : "m"(*p) : "memory" );
}
static inline void a_dec(volatile int *p)
{
	__asm__ __volatile__(
		"lock ; decl %0"
		: "=m"(*p) : "m"(*p) : "memory" );
}
static inline void a_store(volatile int *p, int x)
{
	__asm__ __volatile__(
		"mov %1, %0 ; lock ; orl $0,(%%rsp)"
		: "=m"(*p) : "r"(x) : "memory" );
}
static inline int a_ctz_64(uint64_t x)
{
	__asm__( "bsf %1,%0" : "=r"(x) : "r"(x) );
	return x;
}
static inline int a_clz_64(uint64_t x)
{
	__asm__( "bsr %1,%0 ; xor $63,%0" : "=r"(x) : "r"(x) );
	return x;
}
static inline void a_spin(void){ __asm__ __volatile__( "pause" : : : "memory" ); }

int main(void){
	volatile int v = 5;
	int old;
	old = a_cas(&v, 5, 9);           if(old != 5 || v != 9) return 1;
	old = a_cas(&v, 5, 7);           if(old != 9 || v != 9) return 2;   /* failed cas: unchanged */
	old = a_swap(&v, 3);             if(old != 9 || v != 3) return 3;
	old = a_fetch_add(&v, 10);       if(old != 3 || v != 13) return 4;
	a_and(&v, 0x0c);                 if(v != 12) return 5;
	a_or(&v, 0x03);                  if(v != 15) return 6;
	a_inc(&v);                       if(v != 16) return 7;
	a_dec(&v); a_dec(&v);            if(v != 14) return 8;
	a_store(&v, 77);                 if(v != 77) return 9;
	if(a_ctz_64(0x40) != 6) return 10;
	if(a_clz_64(1) != 63) return 11;
	if(a_clz_64(0x8000000000000000UL) != 0) return 12;
	a_spin();
	return 0;
}
