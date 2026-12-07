/*
 * Grammar coverage (reference manual, section 8): a function-pointer parameter (arg: xtname ( indsp ) ( arglist )).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
int dbl(int x) { return 2*x; }
int apply(int (*f)(int), int v) { return (*f)(v); }
void main(void) { print("%d\n", apply(dbl, 21)); }
