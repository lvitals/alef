/*
 * Grammar coverage (reference manual, section 8): the tag repeated after the body, `aggr Pt { ... } Pt;` (typespec: AGGR ztag { memberlist } ztag).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
aggr Pt { int x; int y; } Pt;
void main(void) { Pt p; p.x = 1; p.y = 2; print("%d\n", p.x+p.y); }
