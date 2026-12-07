/* <tgmath.h> of the Alef libc: type-generic selection AND result type
 * (float/double/long double/int/complex), via its __typeof__ path
 * (alefc defines __alefc__). glibc's <tgmath.h> rejects non-GNU
 * compilers outright, so this runs against the Alef libc only. */
#include <tgmath.h>
#include <complex.h>
#include <stdio.h>
int main(void){
  float f = 4.0f; double d = 9.0; long double l = 16.0L; int i = 25;
  double complex z = 3.0 + 4.0*I;
  int ok = sizeof(sqrt(f)) == 4 && sqrt(f) == 2.0f && sizeof(sqrt(d)) == 8 && sqrt(d) == 3.0 &&
    sizeof(sqrt(l)) == 16 && sqrt(l) == 4.0L && sizeof(sqrt(i)) == 8 && sqrt(i) == 5.0 &&
    sizeof(pow(f, f)) == 4 && sizeof(pow(f, d)) == 8 && sizeof(fabs(z)) == 8 && fabs(z) == 5.0 &&
    sizeof(sin(z)) == 16 && creal(sqrt(-4.0 + 0.0*I)) == 0.0 && cimag(sqrt(-4.0 + 0.0*I)) == 2.0;
  printf("%s\n", ok ? "ok" : "bad");
  return !ok;
}
