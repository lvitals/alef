/* R1: global (and static) struct / array-of-struct initializers must
 * follow member layout. The C99 backend emits aggregates as opaque
 * byte blobs; `{1, 2}` must become the int bytes, not b[0]=1,b[1]=2
 * (which made pos.x read as 513). Covered on -6 and on alefc→C→cc. */
#include <stdio.h>

struct pt {
	int x, y;
};

struct pt pos = { 1, 2 };
struct pt tab[2] = { { 10, 20 }, { 30, 40 } };
static struct pt hidden = { 7, 8 };

struct nested {
	struct pt p;
	int z;
};
struct nested nest = { { 1, 2 }, 3 };

int
main(void)
{
	int ok;

	ok = pos.x == 1 && pos.y == 2 &&
		tab[0].x == 10 && tab[0].y == 20 &&
		tab[1].x == 30 && tab[1].y == 40 &&
		hidden.x == 7 && hidden.y == 8 &&
		nest.p.x == 1 && nest.p.y == 2 && nest.z == 3;
	printf("%s\n", ok ? "ok" : "FAIL");
	return !ok;
}
