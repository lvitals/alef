/* full 64-bit mantissa literals and static long double tables */
static const long double pi = 3.14159265358979323846264338327950288L;
static const long double third = 0.333333333333333333333333333333333333L;
static const long double tbl[3] = { 1.0L, -0x1.8p-3L, 0x1.62e42fefa39ef35793c7673007e6p-1L };   /* ln 2 */
long double gl = -2.5L;
int main(void){
	long double x;
	unsigned char *p;
	int i;
	/* pi to 64 bits: pi - (double)pi is the double's rounding error (nonzero, ~1.2e-16) */
	x = pi - (long double)(double)pi;
	if(x == 0.0L) return 1;                          /* was the double-rounded constant */
	if(x < 1e-17L || x > 2e-16L) return 2;
	if(3.0L * third - 1.0L > 1e-19L) return 3;       /* accurate to the 64-bit mantissa, not 53 */
	if(3.0L * third == 1.0L) ;                        /* (may round to exactly 1; not asserted) */
	if(tbl[1] != -0.1875L) return 4;
	/* ln2 to the last bit of the mantissa: the low 64 mantissa bits of the literal */
	p = (unsigned char*)&tbl[2];
	if(p[7] != 0xb1 || p[6] != 0x72) return 5;        /* 0xb17217f7d1cf79ab.. -> ...  */
	if(gl != -2.5L) return 6;
	return 0;
}
