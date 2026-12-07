/* A designated initializer followed by plain, sequential elements -
 * real C99 semantics: an explicit `[N] = value` resets the running
 * element cursor to N, and subsequent UNDESIGNATED elements continue
 * from N+1 - not from wherever they'd have landed had the designator
 * never appeared. `[1] = 20, 30, 40` here must land at indices 1, 2,
 * 3, not 1, 2 followed by some other slot.
 *
 * Expected: exit(30) (tab[2]). */
extern void exit(int);

int tab[4] = {
	0,
	[1] = 20,
	30,
	40,
};

void main(void)
{
	exit(tab[2]);
}
