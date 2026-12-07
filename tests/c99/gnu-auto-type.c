/* GNU __auto_type: the initializer's type (arrays/functions decay). */
#include <stdio.h>
static int arr[4] = {1,2,3,4};
__auto_type ga = 2.5;
int main(void){
  __auto_type a = 3;
  __auto_type b = 3L * a;
  __auto_type p = arr;
  __auto_type f = main;
  __auto_type d = ga * 2;
  const char *s = "x";
  __auto_type t = s;
  int ok = sizeof a == 4 && sizeof b == 8 && p[2] == 3 && sizeof p == 8 && f == main && d == 5.0 && sizeof ga == 8 && *t == 'x';
  printf("%s\n", ok ? "ok" : "bad");
  return !ok;
}
