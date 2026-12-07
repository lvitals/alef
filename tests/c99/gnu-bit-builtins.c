/* GCC bit builtins (ctz/clz/popcount/ffs/parity [l|ll], bswap16/32/64,
 * expect, constant_p): rewritten into plain expressions by type.c
 * bitbuiltin(); checked against gcc's own results over boundary values. */
#include <stdio.h>
static volatile unsigned long long vals[] = { 1, 2, 3, 8, 0x80, 0xff, 0x100, 0x12345678, 0x80000000u, 0xffffffffu, 0x100000000ULL, 0x8000000000000000ULL, 0xdeadbeefcafebabeULL, 0x0123456789abcdefULL };
int main(void){
  unsigned long h = 0; int i;
  for(i = 0; i < (int)(sizeof vals/sizeof vals[0]); i++){
    unsigned long long x = vals[i]; unsigned int y = (unsigned int)x;
    if (y) h = h*31 + __builtin_ctz(y) + 7*__builtin_clz(y);
    h = h*31 + __builtin_popcount(y) + 3*__builtin_parity(y) + 5*__builtin_ffs((int)y);
    h = h*31 + __builtin_ctzll(x) + 7*__builtin_clzll(x) + __builtin_popcountll(x) + __builtin_parityll(x) + __builtin_ffsll((long long)x);
    h = h*31 + __builtin_popcountl((unsigned long)x) + __builtin_ctzl((unsigned long)x);
    h = h*31 + __builtin_bswap16((unsigned short)x) + __builtin_bswap32(y) + (unsigned long)__builtin_bswap64(x);
  }
  if (h != 0xdab59dce6fc60010UL) { printf("hash %lx\n", h); return 1; }
  printf("ok %d %d %d %llx %d\n", __builtin_ctz(8), __builtin_clzll(1ULL), __builtin_popcount(0xffu), (unsigned long long)__builtin_bswap64(0x1122334455667788ULL), __builtin_expect(h != 0, 1));
  static int g = __builtin_popcount(0xf0u);
  return g != 4 || !__builtin_constant_p(3) || __builtin_constant_p(h);
}
