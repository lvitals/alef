/* Named bitfields share a storage unit and preserve neighboring fields on
 * assignment, compound assignment, and prefix/postfix increment. */
typedef struct Bits Bits;
struct Bits {
	unsigned int low:5;
	unsigned int middle:6;
	unsigned int high:5;
};

int
main(void)
{
	Bits b;

	b.low = 3;
	b.middle = 17;
	b.high = 9;
	b.middle += 2;
	if(b.low++ != 3)
		return 2;
	if(++b.high != 10)
		return 3;
	if(b.low != 4 || b.middle != 19 || b.high != 10)
		return 1;
	return 0;
}
