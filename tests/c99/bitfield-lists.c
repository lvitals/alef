/* Several bitfields in one declaration (`unsigned a:3, b:5;`), unnamed
 * bitfields that pack (`int :4;`) and never take an initializer, `int :0;`
 * closing the storage unit, and global bitfield initializers merging into
 * the shared unit. Layout matches gcc (SysV). */
#include <stdio.h>

struct Z { char c; int :0; char d; };
struct Q { char c; int :4; char e; };
struct G { unsigned a:3, b:5; int c:4, :4, d:8; unsigned e:2, f; };
struct G g = { 5, 17, -3, 100, 3, 77 };

int main(void)
{
	struct G x = { 5, 17, -3, 100, 3, 77 };
	struct Z z = { 1, 2 };

	x.b += 2;
	if (sizeof(struct Z) != 5 || (char *)&z.d - (char *)&z != 4 || z.d != 2) {
		printf("Z\n");
		return 1;
	}
	if (sizeof(struct Q) != 3) {
		printf("Q %d\n", (int)sizeof(struct Q));
		return 1;
	}
	if (sizeof x != 8 || x.a != 5 || x.b != 19 || x.c != -3 || x.d != 100 ||
	    x.e != 3 || x.f != 77) {
		printf("local %u %u %d %d %u %u\n", x.a, x.b, x.c, x.d, x.e, x.f);
		return 1;
	}
	if (g.a != 5 || g.b != 17 || g.c != -3 || g.d != 100 || g.e != 3 || g.f != 77) {
		printf("global %u %u %d %d %u %u\n", g.a, g.b, g.c, g.d, g.e, g.f);
		return 1;
	}
	printf("ok\n");
	return 0;
}
