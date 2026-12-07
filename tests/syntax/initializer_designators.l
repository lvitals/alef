/*
 * Grammar coverage (reference manual, section 8): Alef initializer designators: `.member value` and `[index] { value }` (zelist).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
aggr P { int x; int y; };
P p = { .y 7, .x 3 };
int a[4] = { [2] { 9 } };
void main(void) { print("%d %d %d\n", p.x, p.y, a[2]); }
