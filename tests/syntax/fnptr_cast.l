/*
 * Grammar coverage (reference manual, section 8): a cast to a function-pointer type (typecast: xtname ( indsp ) ( arglist )).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
int dbl(int x) { return 2*x; }
void main(void) { void *p; int r; p = dbl; r = ((int(*)(int))p)(8); print("%d\n", r); }
