/*
 * A channel declared with a list of types, `chan(int, byte*, Point)`,
 * supplies a variant protocol (reference manual 4.3.1): any of those
 * types can be sent on it, and the receiver demultiplexes by type.
 *
 * That is a form of alt (6.4) where every case is a simple assignment
 * from a receive: the type of the left-hand side picks the variant.
 * The cases must be exhaustive - one per type in the union of all the
 * channels' protocols - and no type may come from more than one
 * channel. A send just uses the type of the value sent.
 */
#include <alef.h>

aggr Point {
	int	x;
	int	y;
};

typedef chan(int, byte*, Point) Msgch;

int
is25(float *p)
{
	int i;

	for(i = 0; i < 6; i++)
		if(((byte*)p)[i] != 0)
			return 0;
	return ((byte*)p)[6] == 4 && ((byte*)p)[7] == 0x40;
}

void
producer(Msgch c, chan(float) f)
{
	Point p;

	c <-= 42;
	c <-= "hello";
	p.x = 3;
	p.y = 4;
	c <-= p;
	f <-= 2.5;		/* a second, plain channel in the same alt */
	c <-= 0;		/* the int 0 ends the conversation */
}

void
main(void)
{
	Msgch c;
	chan(float) f;
	int i;
	byte *s;
	Point p;
	float x;

	ALEF_stack = 512;
	alloc c, f;
	proc producer(c, f);
	for(;;) {
		alt {
		case i = <-c:
			print("int %d\n", i);
			if(i == 0) {
				print("done\n");
				return;
			}
			break;
		case s = <-c:
			print("string %s\n", s);
			break;
		case p = <-c:
			print("Point (%d,%d)\n", p.x, p.y);
			break;
		case x = <-f:
			if(is25(&x))
				print("float 2.5\n");
			else
				print("float corrupt\n");
			break;
		}
	}
}
