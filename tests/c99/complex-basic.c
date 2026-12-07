/* C99 _Complex: construction, real/imaginary parts, + - * /, conversions, and
 * passing/returning complex values (SSE-class aggregates in the SysV ABI). */
static double _Complex mk(double a, double b) { return __builtin_complex(a, b); }
static double re(double _Complex z) { return (double)z; }
static double im(double _Complex z) { return __builtin_cimag(z); }
static double _Complex mul(double _Complex a, double _Complex b) { return a * b; }
static double _Complex add(double _Complex a, double _Complex b) { return a + b; }
static double _Complex sub(double _Complex a, double _Complex b) { return a - b; }
static double _Complex dv(double _Complex a, double _Complex b) { return a / b; }
static float _Complex mkf(float a, float b) { return __builtin_complex(a, b); }
static float imf(float _Complex z) { return __builtin_cimag(z); }
int main(void){
  double _Complex z = mk(3.0, 4.0), w = mk(1.0, 2.0);
  double _Complex p = mul(z, w);     /* 3+4i * 1+2i = -5+10i */
  if(re(p) != -5.0 || im(p) != 10.0) return 1;
  p = add(z, w);                     /* 4+6i */
  if(re(p) != 4.0 || im(p) != 6.0) return 2;
  p = sub(z, w);                     /* 2+2i */
  if(re(p) != 2.0 || im(p) != 2.0) return 3;
  p = dv(z, w);                      /* (3+4i)/(1+2i) = 2.2 - 0.4i */
  if(re(p) < 2.19 || re(p) > 2.21 || im(p) > -0.39 || im(p) < -0.41) return 4;
  double _Complex q = 2.0;           /* real -> complex */
  if(re(q) != 2.0 || im(q) != 0.0) return 5;
  q = z * 2.0;
  if(re(q) != 6.0 || im(q) != 8.0) return 6;
  float _Complex f = mkf(1.5f, -2.5f);
  if(imf(f) != -2.5f) return 7;
  double _Complex g = f;             /* float complex -> double complex */
  if(re(g) != 1.5 || im(g) != -2.5) return 8;
  return 0;
}
