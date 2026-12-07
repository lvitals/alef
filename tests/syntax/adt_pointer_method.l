/*
 * Grammar coverage (reference manual, section 8): a method called through a pointer, `p->inc()`.
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
adt Ctr { extern int n; void inc(*Ctr); };
void Ctr.inc(Ctr *c) { c->n++; }
void main(void) { Ctr *p; alloc p; p->inc(); p->inc(); print("%d\n", p->n); }
