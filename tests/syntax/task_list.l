/*
 * Grammar coverage (reference manual, section 8): several tasks from one statement, `task f(), g();` (TASK elist).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
void w(chan(int) c, int v) { c <-= v; }
void main(void) { chan(int) c; int a, b; alloc c; task w(c, 10), w(c, 20); a = <-c; b = <-c; print("%d\n", a+b); }
