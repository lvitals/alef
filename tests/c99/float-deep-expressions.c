/* right-nested Horner polynomial 12 levels deep: needs Sethi-Ullman ordering */
static double horner(double z){
	return 1.0 + z*(2.0 + z*(3.0 + z*(4.0 + z*(5.0 + z*(6.0 + z*(7.0 + z*(8.0 + z*(9.0 + z*(10.0 + z*(11.0 + z*12.0))))))))));
}
static float hornerf(float z){
	return 1.0f + z*(2.0f + z*(3.0f + z*(4.0f + z*(5.0f + z*(6.0f + z*(7.0f + z*(8.0f + z*(9.0f + z*(10.0f + z*(11.0f + z*12.0f))))))))));
}
static double mixed(double a, double b, double c, double d, double e, double f, double g, double h){
	/* non-commutative with the heavy operand on the right */
	return a - (b - (c - (d - (e - (f - (g - h))))));
}
int main(void){
	double x, y;
	if(horner(1.0) != 78.0) return 1;          /* 1+2+...+12 = 78 */
	if(hornerf(1.0f) != 78.0f) return 2;
	if(horner(2.0) != 1.0 + 2.0*(2.0 + 2.0*(3.0 + 2.0*(4.0 + 2.0*(5.0 + 2.0*(6.0 + 2.0*(7.0 + 2.0*(8.0 + 2.0*(9.0 + 2.0*(10.0 + 2.0*(11.0 + 2.0*12.0))))))))))) return 3;
	if(mixed(8,7,6,5,4,3,2,1) != 4.0) return 4;   /* 8-(7-(6-(5-(4-(3-(2-1)))))) = 4 */
	x = (y = 3.5) + 1.0;                        /* assignment used as a value */
	if(x != 4.5 || y != 3.5) return 5;
	return 0;
}
