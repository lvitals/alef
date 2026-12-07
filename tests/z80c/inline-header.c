/* A header's `inline` functions, in two units of one program: each unit
 * uses a local copy, so the link sees no second definition.
 * expect: 0
 * also: units/inline-other.c
 */
#include "units/inline.h"

int other(void);

int main(void)
{
	return other() + twice(1) == 8 ? 0 : 1;
}
