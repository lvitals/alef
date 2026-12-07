/*
 * Control flow is almost entirely C's: if/else, for, while, do/while,
 * switch/case/default, break, continue, goto. The one Alef addition
 * is the iterator operator `::`: `lo::hi` repeatedly executes the
 * statement it appears in, substituting an implicit counter running
 * from `lo` up to (not including) `hi` - a compact way to fill or
 * scan a range of an array in a single expression statement.
 */
#include <alef.h>

void
main(void)
{
	int i, a[10];

	for(i = 0; i < 5; i++)
		print("for:%d ", i);
	print("\n");

	i = 0;
	while(i < 5) {
		print("while:%d ", i);
		i++;
	}
	print("\n");

	i = 0;
	do {
		print("do:%d ", i);
		i++;
	} while(i < 5);
	print("\n");

	switch(i) {
	case 5:
		print("switch: five\n");
		break;
	default:
		print("switch: other\n");
		break;
	}

	/* fill a[0..9] with 0..9, then print it back - one statement each */
	a[i=0::10] = i;
	print("iterator fill: ");
	for(i = 0; i < 10; i++)
		print("%d ", a[i]);
	print("\n");
}
