/*
 * Grammar coverage (reference manual, section 8): function-pointer declarators, `int (*fp)(int)` and `int *(*gp)(int*)` (vardecl).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
int dbl(int x) { return 2*x; }
int *id(int *p) { return p; }
void main(void) { int (*fp)(int); int *(*gp)(int*); int v; fp = dbl; gp = id; v = 4; print("%d %d\n", (*fp)(5), *(*gp)(&v)); }
