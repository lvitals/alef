/* Imaginary constants (`2.0i`, `1.5fi`, `2.5Li`, `4i`) and musl's I =
 * (0.0f+1.0fi): the lexer rejected the suffix, so <complex.h>'s I did not
 * compile. File-scope initializers fold to a constant (type.c cxfold). */
#include <complex.h>
#include <stdio.h>
static double complex g = 3.0 + 2.0*I;
int main(void){
  double complex z = 2.0*I;
  float complex f = 1.5fi;
  long double complex l = 2.5Li;
  double complex w = (1.0 + 2.0*I) * (1.0 + 2.0*I);
  double complex n = 4i;
  _Complex double gi = 2.0iF, gl = 3.0iL;	/* glibc's own suffix order */
  if (__imag__ gi != 2.0 || __imag__ gl != 3.0) return 2;
  printf("%g %g | %g | %Lg | %g %g | %g | %g %g\n", creal(z), cimag(z), cimagf(f), cimagl(l), creal(w), cimag(w), cimag(n), creal(g), cimag(g));
  return !(cimag(z)==2.0 && cimagf(f)==1.5f && cimagl(l)==2.5L && creal(w)==-3.0 && cimag(w)==4.0 && cimag(n)==4.0 && creal(g)==3.0 && cimag(g)==2.0);
}
