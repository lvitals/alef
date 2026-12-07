/*
 * Grammar coverage (reference manual, section 8): `par` with a single statement.
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
void main(void) { int a; par { a = 5; } print("%d\n", a); }
