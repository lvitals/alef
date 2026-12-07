/* Four widely separated cases must keep the linear compare chain. */
extern void exit(int);

int pick(int n)
{
	switch(n) {
	case -1000000: return 3;
	case -100: return 5;
	case 100: return 7;
	case 1000000: return 11;
	default: return 13;
	}
}

void main(void)
{
	exit(pick(-1000000) + pick(-99) + pick(100) + pick(1000000));
}
