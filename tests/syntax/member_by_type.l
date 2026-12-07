/*
 * Grammar coverage (reference manual, section 8): an unnamed member referenced by its type name, `p.Pt.x` (term . stag, stag: TYPENAME).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
aggr Pt { int x; int y; };
aggr Px { Pt; int c; };
void main(void) { Px p; p.x = 1; p.y = 2; p.c = 3; print("%d %d\n", p.Pt.x, p.Pt.y); }
