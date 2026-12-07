/* Dense enough for the amd64 jump-table lowering, with a negative minimum,
 * holes, default dispatch, and values on both sides of the table range. */
extern void exit(int);

int pick(int n)
{
	switch(n) {
	case -3: return 2;
	case -1: return 3;
	case 0: return 5;
	case 2: return 7;
	case 3: return 11;
	default: return 13;
	}
}

void main(void)
{
	exit(pick(-4) + pick(-3) + pick(-2) + pick(-1) + pick(0) +
	     pick(1) + pick(2) + pick(3) + pick(4));
}
