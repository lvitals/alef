/* the exact x87 / SSE templates of musl's src/math/x86_64/*.c */
typedef unsigned long long uint64_t;
static long double fabsl_(long double x){ __asm__ ("fabs" : "+t"(x)); return x; }
static long double sqrtl_(long double x){ __asm__ ("fsqrt" : "+t"(x)); return x; }
static long double rintl_(long double x){ __asm__ ("frndint" : "+t"(x)); return x; }
static long long llrintl_(long double x){ long long r; __asm__ ("fistpll %0" : "=m"(r) : "t"(x) : "st"); return r; }
static long double fmodl_(long double x, long double y){
	unsigned fpsr;
	do __asm__ ("fprem; fnstsw %%ax" : "+t"(x), "=a"(fpsr) : "u"(y));
	while (fpsr & 0x400);
	return x;
}
static double sqrt_(double x){ __asm__ ("sqrtsd %1, %0" : "=x"(x) : "x"(x)); return x; }
static float sqrtf_(float x){ __asm__ ("sqrtss %1, %0" : "=x"(x) : "x"(x)); return x; }
static long lrint_(double x){ long r; __asm__ ("cvtsd2si %1, %0" : "=r"(r) : "x"(x)); return r; }
static double fabs_(double x){
	double t;
	__asm__ ("pcmpeqd %0, %0" : "=x"(t));          /* t = ~0 */
	__asm__ ("psrlq   $1, %0" : "+x"(t));          /* t >>= 1 */
	__asm__ ("andps   %1, %0" : "+x"(x) : "x"(t)); /* x &= t */
	return x;
}
int main(void){
	if(fabsl_(-2.5L) != 2.5L) return 1;
	if(sqrtl_(2.25L) != 1.5L) return 2;
	if(sqrtl_(2.0L) * sqrtl_(2.0L) - 2.0L > 1e-18L) return 3;      /* full x87 precision */
	if(rintl_(2.5L) != 2.0L || rintl_(3.5L) != 4.0L || rintl_(-1.4L) != -1.0L) return 4;   /* round to nearest even */
	if(llrintl_(41.6L) != 42 || llrintl_(-7.2L) != -7) return 5;
	if(fmodl_(10.5L, 3.0L) != 1.5L) return 6;
	if(fmodl_(1e30L, 7.0L) < 0.0L) return 7;                       /* loops until fprem completes */
	if(sqrt_(16.0) != 4.0) return 8;
	if(sqrtf_(9.0f) != 3.0f) return 9;
	if(lrint_(2.7) != 3 || lrint_(-2.7) != -3) return 10;
	if(fabs_(-3.5) != 3.5 || fabs_(3.5) != 3.5) return 11;
	return 0;
}
