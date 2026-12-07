/*
 * Grammar coverage (reference manual, section 8): `rescue name { ... }` and `raise name;` (rbody: IDENTIFIER block, RAISE zlab).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
void main(void) { int x; x = 0; rescue bad { print("rescued %d\n", x); return; } x = 5; raise bad; print("not here\n"); }
