/*
 * Grammar coverage (reference manual, section 8): an adt method whose receiver is passed by value, `int get(.C)` (arglist: . xtname).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
adt C { extern int n; int get(.C); };
int C.get(C c) { return c.n; }
void main(void) { C c; c.n = 9; print("%d\n", c.get()); }
