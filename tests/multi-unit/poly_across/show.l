#include <alef.h>
typedef Poly;
aggr Point { int x; int y; };
void
show(Poly v)
{
	typeof v {
	case byte*:
		print("string %s\n", v);
		break;
	case int:
		print("int %d\n", v);
		break;
	case Point:
		print("Point %d %d\n", v.x, v.y);
		break;
	default:
		print("other\n");
		break;
	}
}
