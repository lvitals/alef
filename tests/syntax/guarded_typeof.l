/*
 * Grammar coverage (reference manual, section 8): `typeof v !{ case T: ... }`, a guarded type caselist (tbody).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
typedef P;
void main(void) { P v; v = (alloc P)3; typeof v !{ case int: print("int %d\n", v); break; default: break; } }
