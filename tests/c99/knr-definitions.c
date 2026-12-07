/* K&R definitions: identifier list + declarations before the body,
 * implicit int, array decay, float received as double. */
#include <stdio.h>
#include <string.h>
int add(a, b) int a; int b; { return a + b; }
long mix(n, s, d, f) char *s; double d; float f; int n; { return n + (long)strlen(s) + (long)d + (long)f; }
int implicit(x, y) { return x * y; }
static int arr(v, n) int v[]; int n; { int i, t = 0; for (i = 0; i < n; i++) t += v[i]; return t; }
int main(void) {
  int v[3] = {1, 2, 3};
  long m = mix(4, "abc", 2.5, 1.5f);
  printf("%d %ld %d %d\n", add(1, 2), m, implicit(3, 4), arr(v, 3));
  return !(add(1, 2) == 3 && m == 10 && implicit(3, 4) == 12 && arr(v, 3) == 6);
}
