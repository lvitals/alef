/*
 * Grammar coverage (reference manual, section 8): `check expr, "message";` (CHECK expr info).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
void main(void) { int x; x = 1; check x == 1, "x must be one"; print("ok\n"); }
