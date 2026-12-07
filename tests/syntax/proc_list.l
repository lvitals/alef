/*
 * Grammar coverage (reference manual, section 8): several procs from one statement, `proc f(), g();` (PROC elist).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
void w(chan(int) c, int v) { c <-= v; }
void main(void) { chan(int) c; int a, b; alloc c; proc w(c, 1), w(c, 2); a = <-c; b = <-c; print("%d\n", a+b); }
