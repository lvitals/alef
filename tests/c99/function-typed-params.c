/* A parameter declared with function type is adjusted to pointer to
 * function (C99 6.7.5.3p8): `int f(int)`, `int (f)(int)` (LPeg's
 * lpcode.c/lptree.c), and one returning a pointer. */
static int inc(int x){ return x + 1; }
static int cell = 7;
static int *where(int x){ (void)x; return &cell; }
static int apply(int f(int), int x){ return f(x); }
static int apply2(int (g) (int), int x){ return g(g(x)); }
static int deref(int *h(int), int x){ return *h(x); }
int main(void){
  return apply(inc, 1) == 2 && apply2(inc, 1) == 3 && deref(where, 0) == 7 ? 0 : 1;
}
