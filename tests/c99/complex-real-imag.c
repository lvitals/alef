/* GNU `__real__`/`__imag__` (also `__real`/`__imag`), on complex and real
 * operands, next to `double _Complex` / `float _Complex` spellings. */
#include <stdio.h>
int main(void){
  _Complex double z = __builtin_complex(3.0, 4.0);
  double _Complex w = z * z;
  float _Complex f = __builtin_complex(1.5f, -2.0f);
  double r = __real__ w, i = __imag__ w, x = 5.0;
  printf("%g %g %g %g %g %g\n", r, i, (double)__real__ f, (double)__imag f, __real__ x, __imag__ x);
  return !(r == -7.0 && i == 24.0 && __real__ f == 1.5f && __imag__ f == -2.0f && __real__ x == 5.0 && __imag__ x == 0.0);
}
