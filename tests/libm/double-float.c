
double sqrt(double), sin(double), cos(double), tan(double), exp(double), log(double), atan(double), floor(double), ceil(double), fabs(double), cbrt(double), log10(double), exp2(double), sinh(double), tanh(double), asin(double), acos(double);
float sqrtf(float), sinf(float), cosf(float), expf(float), logf(float), floorf(float), fabsf(float), atanf(float);
double pow(double, double);
static int bad;
static void puts_(char *s){ long n = 0; while(s[n]) n++; __asm__ __volatile__("syscall" : : "a"(1L), "D"(1L), "S"(s), "d"(n) : "rcx", "r11", "memory"); }
static void check(char *name, double got, double want){
	double d = got - want; if(d < 0) d = -d;
	if(d > 1e-12 * (want < 0 ? -want : want) + 1e-300){ bad++; puts_("BAD double: "); puts_(name); puts_("\n"); }
}
static void checkf(char *name, float got, double want){
	double d = (double)got - want; if(d < 0) d = -d;
	if(d > 1e-6 * (want < 0 ? -want : want)){ bad++; puts_("BAD float: "); puts_(name); puts_("\n"); }
}
int main(void){
	check("sqrt", sqrt(2.0), 1.4142135623730951);
	check("sin", sin(1.0), 0.8414709848078965);
	check("cos", cos(1.0), 0.5403023058681398);
	check("tan", tan(0.5), 0.5463024898437905);
	check("exp", exp(1.0), 2.718281828459045);
	check("log", log(10.0), 2.302585092994046);
	check("atan", atan(1.0), 0.7853981633974483);
	check("floor", floor(-2.5), -3);
	check("ceil", ceil(2.1), 3);
	check("fabs", fabs(-3.0), 3.0);
	check("cbrt", cbrt(27.0), 3.0000000000000004);
	check("log10", log10(1000.0), 3.0);
	check("exp2", exp2(10.0), 1024.0);
	check("sinh", sinh(1.0), 1.1752011936438014);
	check("tanh", tanh(0.5), 0.46211715726000974);
	check("asin", asin(0.5), 0.5235987755982989);
	check("acos", acos(0.5), 1.0471975511965979);
	checkf("sqrtf", sqrtf(2.0f), 1.4142135381698608);
	checkf("sinf", sinf(1.0f), 0.8414709568023682);
	checkf("cosf", cosf(1.0f), 0.5403022766113281);
	checkf("expf", expf(1.0f), 2.7182817459106445);
	checkf("logf", logf(10.0f), 2.3025851249694824);
	checkf("floorf", floorf(-2.5f), -3.0);
	checkf("fabsf", fabsf(-3.5f), 3.5);
	checkf("atanf", atanf(1.0f), 0.7853981852531433);
	return bad;
}
