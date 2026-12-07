/* offsetof through __builtin_offsetof, nested members, as a constant. */
#include <stddef.h>
struct In { char c; int arr[4]; };
typedef struct W { int a; struct In in; int view; } W;
char buf[offsetof(W, view)];
int main(void){ return offsetof(W, view) != 24 || offsetof(W, in.arr[2]) != 16 || sizeof(buf) != 24; }
