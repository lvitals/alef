/* long double _Complex: passed in memory, returned in st0 (real) / st1 (imaginary)
 * as in the SysV ABI - including nested calls and returning a call result. */
typedef long double _Complex lc;
static lc mk(long double a, long double b) { return __builtin_complex(a, b); }
static lc mul(lc a, lc b) { return a * b; }
static lc pass(lc z) { return mul(z, z); }
static lc twice(lc z) { lc r = pass(z); return r; }
int main(void){
  lc z = mk(1.0L, 2.0L);
  lc w = pass(z);          /* (1+2i)^2 = -3+4i */
  if((long double)w != -3.0L || __builtin_cimag(w) != 4.0L) return 1;
  lc v = twice(mk(2.0L, 0.0L));
  if((long double)v != 4.0L || __builtin_cimag(v) != 0.0L) return 2;
  return 0;
}
