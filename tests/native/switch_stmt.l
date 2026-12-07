/* switch/case/default with real fallthrough (case 3 falls into case
 * 4, no break between them) and break - the exact shape ordinary C
 * relies on. classify(1): matches case 1, falls into case 2's own
 * body (empty - both share it), r=10, break -> 10. classify(3):
 * matches case 3, r=20, no break, falls into case 4's own body,
 * r=r+1=21, break -> 21. classify(4): matches case 4 directly,
 * r=0+1=1. classify(7): matches nothing, default, r=99.
 * Expected: (10==10)+(21==21)*2+(1==1)*4+(99==99)*8 = 15. */
extern void exit(int);

int
classify(int x)
{
	int r;

	r = 0;
	switch(x){
	case 1:
	case 2:
		r = 10;
		break;
	case 3:
		r = 20;
	case 4:
		r = r + 1;
		break;
	default:
		r = 99;
	}
	return r;
}

void main(void)
{
	int a, b, c, d;

	a = classify(1);
	b = classify(3);
	c = classify(4);
	d = classify(7);
	exit((a==10) + (b==21)*2 + (c==1)*4 + (d==99)*8);
}
