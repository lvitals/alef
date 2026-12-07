/*
 * `typedef Name;` (no type) declares a polymorphic type: a variable of
 * type Name can hold a value of any type. It's a "fat pointer" - a
 * type tag plus a pointer to storage - so, like a channel, it gets its
 * storage from the runtime, via the `(alloc Name)expr` cast.
 *
 *   a = b       copies the fat pointer: a and b share one value.
 *   a := b      copies the *value* into a's own existing storage
 *               (both must already hold the same type).
 *   zerox a     a new fat pointer to a fresh copy of a's value.
 *   typeof a    the only way to get the value back: like switch, but
 *   { case T: } on the dynamic type, with `a` narrowed to T inside
 *               the case.
 */
#include <alef.h>

typedef Poly;

aggr Point {
	int	x;
	int	y;
};

void
show(byte *label, Poly v)
{
	print("%s: ", label);
	typeof v {
	case int:
		print("int %d\n", v);
		break;
	case float:
		print("float %g\n", v);
		break;
	case byte*:
		print("string %s\n", v);
		break;
	case Point:
		print("Point (%d,%d)\n", v.x, v.y);
		break;
	default:
		print("something else\n");
		break;
	}
}

void
main(void)
{
	Poly a, b, c, vals[4];
	Point pt;
	int i;

	pt.x = 3;
	pt.y = 4;
	vals[0] = (alloc Poly)42;
	vals[1] = (alloc Poly)2.5;
	vals[2] = (alloc Poly)"hello";
	vals[3] = (alloc Poly)pt;
	for(i = 0; i < 4; i++)
		show("vals", vals[i]);

	a = (alloc Poly)1;
	b = a;			/* reference: a and b share storage */
	c = zerox a;		/* deep copy: c has its own */
	b := (alloc Poly)2;	/* value copy into the shared storage */
	show("a", a);
	show("b", b);
	show("c", c);
}
