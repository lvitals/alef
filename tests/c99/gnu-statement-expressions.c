/* GNU statement expressions ({ ... }): value of the last expression
 * statement (int, double, long double, struct, pointer), nesting, loops
 * inside, void form as a statement, the MAX/__typeof__ macro idiom. */
#include <stdio.h>
#define MAX(a, b) ({ __typeof__(a) _a = (a), _b = (b); _a > _b ? _a : _b; })
struct P { int x, y; };
static int calls;
static int bump(void) { return ++calls; }
int main(void){
  int x = ({ int y = 3; y * 2; });
  int s = ({ int i, t = 0; for (i = 1; i <= 10; i++) t += i; t; });
  int m = MAX(bump(), 0);                   /* bump() evaluated once */
  double d = MAX(2.5, 1.0);
  int nest = ({ int a = ({ int b = 4; b + 1; }); a * 10; });
  ({ calls += 100; });                      /* void, as a statement */
  struct P p = ({ struct P q = { 7, 8 }; q; });
  if (({ int z = x; z > 5; }))
    x += 1;
  char *str = ({ "text"; });
  long double q = ({ long double t = 1.5L; t * 2; });
  float fl = ({ 2.5f; });
  int ok = x == 7 && s == 55 && m == 1 && d == 2.5 && nest == 50 && calls == 101 && p.x == 7 && p.y == 8 && str[1] == 'e' && q == 3.0L && fl == 2.5f;
  printf("%s %d %d %d %g %d %d %d\n", ok ? "ok" : "bad", x, s, m, d, nest, calls, p.y);
  return !ok;
}
