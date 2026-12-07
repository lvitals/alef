/*
 * Grammar coverage (reference manual, section 8): a union declaration and sizeof.
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
union U { int i; float f; };
void main(void) { U u; u.i = 65; print("%d %d\n", u.i, sizeof u); }
