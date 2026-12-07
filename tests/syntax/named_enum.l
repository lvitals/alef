/*
 * Grammar coverage (reference manual, section 8): a named enum with explicit values and a trailing comma (typespec: ENUM ztag { setlist }, sname: empty).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
enum Colour { Red, Green = 5, Blue, };
void main(void) { Colour c; c = Blue; print("%d %d %d\n", Red, Green, c); }
