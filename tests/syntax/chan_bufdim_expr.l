/*
 * Grammar coverage (reference manual, section 8): a channel buffer size given by a constant expression (bufdim).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
enum { N = 2 };
void main(void) { chan(int)[N*2] c; int i, s; alloc c; for(i = 0; i < 4; i++) c <-= i; s = 0; for(i = 0; i < 4; i++) s += <-c; print("%d\n", s); }
