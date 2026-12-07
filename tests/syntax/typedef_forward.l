/*
 * Grammar coverage (reference manual, section 8): `typedef aggr Node;` before the aggr is defined (decl: TYPEDEF ztname vardecl, ztname: AGGR).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
typedef aggr Node;
aggr Node { int v; Node *next; };
void main(void) { Node n; n.v = 3; n.next = nil; print("%d\n", n.v); }
