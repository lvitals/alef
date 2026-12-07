/* An aggregate-valued lvalue initialises a struct/union member as a whole
 * (`.v = e.v`, `{ 2, pe->v }`), designated or positional. */
union V { int i; void *p; };
struct I { int s; union V v; };
struct N { int n; union V v; };
struct P { long a, b; };
struct Q { struct P p; long c; };
int main(void){
  struct N e; struct N *pe = &e; struct P pp; struct Q q0;
  e.n = 9; e.v.i = 42; pp.a = 5; pp.b = 6;
  struct I si = { .s = 1, .v = e.v };
  struct I sj = { 2, pe->v };
  struct Q q = { .p = pp, .c = 7 };
  struct Q q2 = { pp, 8 };
  (void)q0;
  return si.s == 1 && si.v.i == 42 && sj.v.i == 42 && q.p.b == 6 && q.c == 7 && q2.p.a == 5 && q2.c == 8 ? 0 : 1;
}
