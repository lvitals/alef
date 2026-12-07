static long double addl(long double a, long double b){ return a + b; }
long double gld;
struct S { char c; long double v; int k; };
int main(void){
	long double a = 1.0L, b, c;
	double d;
	float f;
	int i;
	struct S s;
	b = a + 0x1p-60L;                   /* needs a 64-bit mantissa */
	if(b == a) return 1;
	if((b - a) != 0x1p-60L) return 2;
	c = a * 3.0L;  if(c != 3.0L) return 3;
	c = c / 4.0L;  if(c != 0.75L) return 4;
	c = -c;        if(c != -0.75L) return 5;
	c += 1.0L;     if(c != 0.25L) return 6;
	c *= 8.0L;     if(c != 2.0L) return 7;
	d = c;         if(d != 2.0) return 8;          /* long double -> double */
	f = c;         if(f != 2.0f) return 9;         /* -> float */
	c = 5.5;       if(c != 5.5L) return 10;        /* double -> long double */
	c = 1.25f;     if(c != 1.25L) return 11;       /* float -> */
	i = 7;  c = i; if(c != 7.0L) return 12;        /* int -> */
	i = (int)c;    if(i != 7) return 13;           /* -> int */
	i = (int)-3.75L; if(i != -3) return 14;        /* truncation */
	if(!(a < b)) return 15;
	if(!(b > a)) return 16;
	if(!(a <= a) || !(a >= a)) return 17;
	if(a != 1.0L || !(a == 1.0L)) return 18;
	gld = 2.5L; gld = gld + gld;  if(gld != 5.0L) return 19;
	s.c = 1; s.v = 9.5L; s.k = 3;
	if(s.v != 9.5L || s.c != 1 || s.k != 3) return 20;
	if(sizeof(s) != 48) return 21;                 /* char + pad to 16, 16, int + pad to 16 */
	{ long double *p = &gld; *p = 1.5L; if(gld != 1.5L) return 22; *p += 1.0L; if(gld != 2.5L) return 23; }
	return 0;
}
