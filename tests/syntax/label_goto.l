/*
 * Grammar coverage (reference manual, section 8): a labelled statement and goto (stmnt: IDENTIFIER : stmnt).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
void main(void) { int i; i = 0; top: i++; if(i < 3) goto top; print("%d\n", i); }
