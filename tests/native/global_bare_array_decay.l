/* A bare array NAME (no `&`, no index) used as an initializer element
 * of another global - real C's own implicit array-to-pointer decay,
 * same as a bare function name decaying to its own address. Real,
 * unmodified trigger: vix/config.h's own `default_bindings[]`, a
 * top-level `(const KeyBinding*[]){ bindings_operators, ... }`
 * compound literal whose elements are each a whole OTHER array's own
 * name, used bare.
 *
 * `compoundlit()` (decl.c) never runs a global-scope compound
 * literal's own elements through the strict tasgninit()-driving
 * typechk() that would normally insert an explicit `OADDR` wrapper
 * around an array-decay reference (same reason the sibling bare-
 * function-name case, `writeinit()`'s own note, needs an identical
 * fixup) - `globalinitval()`'s own new `ONAME`-of-`TARRAY` branch
 * (its own note has the full story) is exactly that, for data instead
 * of code.
 *
 * Expected: exit(0) - each pointer in `groups` really points at the
 * first element of the array it names. */
extern void exit(int);

int one[] = { 11, 12, 13 };
int two[] = { 21, 22 };

int **groups = (int*[]){ one, two, 0 };

void
main(void)
{
	if (groups[0] != &one[0])
		exit(1);
	if (groups[1] != &two[0])
		exit(2);
	if (groups[0][1] != 12)
		exit(3);
	if (groups[1][1] != 22)
		exit(4);

	exit(0);
}
