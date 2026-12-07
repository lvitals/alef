#include <alef.h>
/*
 * alt fall-through: a case without break continues into the next
 * communication (manual semantics).
 */
void
feeder(chan(int) c1, chan(int) c2)
{
	c1 <-= 10;
	c2 <-= 20;
}

void
main(void)
{
	chan(int) c1, c2;
	int a, b;

	alloc c1, c2;
	proc feeder(c1, c2);
	alt {
	case a = <-c1:
		/* no break */
	case b = <-c2:
		break;
	}
	print("%d %d\n", a, b);
	terminate(nil);
}
