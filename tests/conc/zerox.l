#include <alef.h>
/*
 * zerox: polymorphic deep copy via polyxerox / dense ALEF_SZOF tables.
 */
typedef Poly;

void
main(void)
{
	Poly a, c;

	a = (alloc Poly)10;
	c = zerox a;
	typeof c {
	case int:
		print("%d\n", c);
		break;
	}
}
