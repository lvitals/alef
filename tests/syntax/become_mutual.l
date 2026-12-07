/*
 * Grammar coverage (reference manual, section 8): `become` between two mutually recursive functions, a million deep.
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
int odd(int);
int even(int n) { if(n == 0) become 1; become odd(n-1); }
int odd(int n) { if(n == 0) become 0; become even(n-1); }
void main(void) { print("%d %d\n", even(1000000), odd(7)); }
