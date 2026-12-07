/*
 * Grammar coverage (reference manual, section 8): `(X)(10, 66.5)` converts each tuple member; destructuring an aggr into a tuple of lvalues.
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
aggr X { int a; byte b; };
aggr R { int a; byte *s; };
void main(void) { X x; R r; int n; byte *s; x = (X)(10, 66.5); r.a = 2; r.s = "two"; (n, s) = r; print("%d %d %d %s\n", x.a, x.b, n, s); }
