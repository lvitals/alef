/* __builtin_{add,sub,mul}_overflow (+ s/u, l/ll spellings): results and
 * overflow flags identical to gcc over 17x17 boundary operand pairs. */
#include <stdio.h>
#include <limits.h>
static volatile long long V[] = { 0, 1, -1, 2, -2, 3, 100, -100, INT_MAX, INT_MIN, (long long)INT_MAX+1, UINT_MAX, LLONG_MAX, LLONG_MIN, LLONG_MAX/2, 3037000500LL, -3037000500LL };
int main(void){
  unsigned long h = 0; int i, j; int ri; unsigned ru; long long rl; unsigned long long rul; short rs;
  int n = sizeof V / sizeof V[0];
  for(i = 0; i < n; i++) for(j = 0; j < n; j++){
    long long a = V[i], b = V[j]; int ia = (int)a, ib = (int)b;
    h = h*131 + __builtin_add_overflow(ia, ib, &ri) + 2*(unsigned)ri;
    h = h*131 + __builtin_sub_overflow(ia, ib, &ri) + 2*(unsigned)ri;
    h = h*131 + __builtin_mul_overflow(ia, ib, &ri) + 2*(unsigned)ri;
    h = h*131 + __builtin_add_overflow(ia, ib, &ru) + 2*ru;
    h = h*131 + __builtin_mul_overflow(ia, ib, &rs) + 2*(unsigned short)rs;
    h = h*131 + __builtin_add_overflow(a, b, &rl) + 2*(unsigned long)rl;
    h = h*131 + __builtin_sub_overflow(a, b, &rl) + 2*(unsigned long)rl;
    h = h*131 + __builtin_mul_overflow(a, b, &rl) + 2*(unsigned long)rl;
    h = h*131 + __builtin_add_overflow((unsigned long long)a, (unsigned long long)b, &rul) + 2*rul;
    h = h*131 + __builtin_sub_overflow((unsigned long long)a, (unsigned long long)b, &rul) + 2*rul;
    h = h*131 + __builtin_mul_overflow((unsigned long long)a, (unsigned long long)b, &rul) + 2*rul;
    h = h*131 + __builtin_sadd_overflow(ia, ib, &ri) + __builtin_umulll_overflow((unsigned long long)a, 3ULL, &rul);
  }
  if (h != 0x9cd9f012b15bb3daUL) { printf("hash %lx\n", h); return 1; }
  printf("ok\n");
  return 0;
}
