/* GNU/C23 typeof(expr|type), __typeof__, __auto_type: file scope and
 * local, arrays keep their type, the SWAP macro idiom. */
#include <stdio.h>
struct S { int a; double d; };
static int gx = 5;
typeof(gx) gy = 6;
__typeof__(struct S *) gp;
#define SWAP(x, y) do { __typeof__(x) _t = (x); (x) = (y); (y) = _t; } while (0)
int main(void){
  int a = 4, arr[7];
  typeof(a + 1) b = a;
  __typeof__(b) c = b;
  typeof(arr) arr2;
  typeof(char *) s = "hi";
  typeof(struct S) st = { 1, 2.5 };
  __typeof(st.d) dd = st.d;
  long L1 = 1, L2 = 2;
  typeof(L1 * 2) big = L1;
  SWAP(L1, L2);
  int ok = c == 4 && sizeof arr2 == sizeof arr && s[1] == 'i' && dd == 2.5 && sizeof big == 8 &&
    L1 == 2 && L2 == 1 && gy == 6 && sizeof gp == 8 && sizeof(typeof(dd)) == 8;
  printf("%s\n", ok ? "ok" : "bad");
  return !ok;
}
