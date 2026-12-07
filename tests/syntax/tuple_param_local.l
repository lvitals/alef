/*
 * Grammar coverage (reference manual, section 8): tuple parameters and locals, `tuple(int, byte*) t;` (arg/autodecl: TUPLE).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
int sum(tuple(int, int) t) { int a, b; (a, b) = t; return a+b; }
void main(void) { tuple(int, byte*) t; int n; byte *s; t = (3, "x"); (n, s) = t; print("%d %s %d\n", n, s, sum((4, 5))); }
