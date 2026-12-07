/* a block-scope typedef hides an outer typedef of the same name and the
 * outer meaning returns when the block closes */
typedef int T;
typedef struct bar bar;
struct bar { int bar; };

static int inner(void)
{
	typedef char T;
	T x;
	return sizeof(x);		/* char: 1 */
}

int main(void)
{
	bar b;
	T y;
	int r = 0;

	if(inner() != 1) r |= 1;
	{
		typedef short T;
		T z;
		if(sizeof(z) != 2) r |= 2;
	}
	if(sizeof(y) != sizeof(int)) r |= 4;
	{
		int T = 7;		/* an object may also hide the typedef */
		if(T != 7) r |= 8;
	}
	b.bar = 3;
	if(b.bar != 3) r |= 16;
	for(int T = 0; T < 2; T++)
		;
	return r;
}
