#ifndef _COMPLEX_IMPL_H
#define _COMPLEX_IMPL_H

#include <complex.h>
#include "libm.h"

#undef __CMPLX
#undef CMPLX
#undef CMPLXF
#undef CMPLXL

/* alefc: no union compound literals; __builtin_complex is handled in type.c
 * (cxbuiltin()). Upstream musl spells this
 * ((union { _Complex t __z; t __xy[2]; }){.__xy = {(x),(y)}}.__z). */
#define __CMPLX(x, y, t) __builtin_complex((t)(x), (t)(y))

#define CMPLX(x, y) __CMPLX(x, y, double)
#define CMPLXF(x, y) __CMPLX(x, y, float)
#define CMPLXL(x, y) __CMPLX(x, y, long double)

hidden double complex __ldexp_cexp(double complex,int);
hidden float complex __ldexp_cexpf(float complex,int);

#endif
