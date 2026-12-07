/* musl's real <complex.h> functions (libc/src/complex/*.c, compiled by alefc)
 * against reference values from Python's cmath. Exercises _Complex arguments
 * and returns, CMPLX construction and complex arithmetic end to end. */
typedef double _Complex dc;
typedef float _Complex fc;

dc cexp(dc), csqrt(dc), clog(dc), csin(dc), ccos(dc), ctan(dc), csinh(dc), ccosh(dc),
	ctanh(dc), casin(dc), cacos(dc), catan(dc), cpow(dc, dc), conj(dc);
double cabs(dc), carg(dc), creal(dc), cimag(dc);
fc cexpf(fc), csqrtf(fc);
float cabsf(fc);
typedef long double _Complex lc;
lc cexpl(lc), csqrtl(lc);

static int bad;
static void puts_(char *s){ long n = 0; while(s[n]) n++; __asm__ __volatile__("syscall" : : "a"(1L), "D"(1L), "S"(s), "d"(n) : "rcx", "r11", "memory"); }
static double dabs(double x){ return x < 0 ? -x : x; }
static void check(char *name, dc got, double re, double im){
	double gr = ((double)(got)), gi = __builtin_cimag(got);
	if(dabs(gr - re) > 1e-12 * (dabs(re) + 1) || dabs(gi - im) > 1e-12 * (dabs(im) + 1)){
		bad++; puts_("BAD complex: "); puts_(name); puts_("\n");
	}
}
static void checkr(char *name, double got, double want){
	if(dabs(got - want) > 1e-12 * (dabs(want) + 1)){ bad++; puts_("BAD real: "); puts_(name); puts_("\n"); }
}

int main(void){
	dc z = __builtin_complex(1.0, 2.0);
	dc w = __builtin_complex(0.5, -0.75);
	check("cexp", cexp(z), -1.1312043837568135, 2.4717266720048188);
	check("csqrt", csqrt(z), 1.272019649514069, 0.7861513777574233);
	check("csqrt(3+4i)", csqrt(__builtin_complex(3.0, 4.0)), 2.0, 1.0);
	check("clog", clog(z), 0.8047189562170503, 1.1071487177940904);
	check("csin", csin(z), 3.165778513216168, 1.959601041421606);
	check("ccos", ccos(z), 2.0327230070196656, -3.0518977991517997);
	check("ctan", ctan(z), 0.0338128260798967, 1.0147936161466335);
	check("csinh", csinh(z), -0.4890562590412937, 1.4031192506220405);
	check("ccosh", ccosh(z), -0.64214812471552, 1.0686074213827783);
	check("ctanh", ctanh(z), 1.16673625724092, -0.24345820118572534);
	check("casin", casin(z), 0.4270785863924761, 1.5285709194809982);
	check("cacos", cacos(z), 1.1437177404024204, -1.5285709194809982);
	check("catan", catan(z), 1.3389725222944935, 0.40235947810852507);
	check("cpow", cpow(z, w), 3.4262701620735085, -0.171335705887893);
	check("conj", conj(z), 1.0, -2.0);
	checkr("cabs", cabs(z), 2.23606797749979);
	checkr("carg", carg(z), 1.1071487177940904);
	checkr("creal", creal(z), 1.0);
	checkr("cimag", cimag(z), 2.0);
	{
		fc f = cexpf(__builtin_complex(1.0f, 2.0f));
		double gr = ((double)(f)), gi = __builtin_cimag(f);
		if(dabs(gr + 1.1312044) > 1e-5 || dabs(gi - 2.4717267) > 1e-5){ bad++; puts_("BAD complex: cexpf\n"); }
		if(dabs(cabsf(__builtin_complex(3.0f, 4.0f)) - 5.0) > 1e-6){ bad++; puts_("BAD real: cabsf\n"); }
	}
	{
		lc l = cexpl(__builtin_complex(1.0L, 2.0L));
		long double gr = (long double)l, gi = __builtin_cimag(l);
		if(dabs((double)(gr + 1.1312043837568135L)) > 1e-12 || dabs((double)(gi - 2.4717266720048188L)) > 1e-12){ bad++; puts_("BAD complex: cexpl\n"); }
		l = csqrtl(__builtin_complex(3.0L, 4.0L));
		if(dabs((double)((long double)l - 2.0L)) > 1e-12 || dabs((double)(__builtin_cimag(l) - 1.0L)) > 1e-12){ bad++; puts_("BAD complex: csqrtl\n"); }
	}
	return bad;
}
