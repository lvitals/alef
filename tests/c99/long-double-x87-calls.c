static long double addl(long double a, long double b){ return a + b; }
static long double mix(int a, long double b, int c, long double d, double e, long double f){
	return a + b * c - d + e + f;          /* odd slot indexes force 16-byte filler slots */
}
static long double many(int a, int b, int c, int d, int e, int f, int g, long double h, int i){
	return a + b + c + d + e + f + g + h + i;   /* ints spilling to the stack, then a long double */
}
static int truncl_(long double x){ return (int)x; }
static long double id(long double x){ return x; }
static long double fact(int n){ return n <= 1 ? 1.0L : n * fact(n - 1); }
static double asdouble(long double x){ return x; }
int main(void){
	long double r;
	if(addl(1.5L, 2.25L) != 3.75L) return 1;
	r = addl(0x1p-62L, 1.0L);     if(r == 1.0L) return 2;                  /* extended precision survives the call */
	if(mix(2, 3.0L, 4, 5.0L, 0.5, 0.25L) != 2 + 12.0L - 5.0L + 0.5 + 0.25L) return 3;
	if(many(1,2,3,4,5,6,7, 8.0L, 9) != 45.0L) return 4;
	if(truncl_(7.9L) != 7) return 5;
	if(id(id(id(2.5L))) != 2.5L) return 6;
	if(fact(10) != 3628800.0L) return 7;
	if(asdouble(id(0.5L)) != 0.5) return 8;
	id(1.0L);                                                             /* unused result must not leak x87 stack */
	{ int k; long double acc = 0.0L; for(k = 0; k < 20; k++){ id(2.0L); acc += id(1.0L); } if(acc != 20.0L) return 9; }
	return 0;
}
