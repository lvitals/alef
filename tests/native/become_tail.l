/* become: functions calling each other with become run in constant stack
 * space - twenty million iterations would overflow an 8 MB stack otherwise */
extern void exit(int);

int pong(int, int);

int
count(int n, int acc)
{
	if(n == 0)
		return acc;
	become count(n-1, acc+1);
}

int
ping(int n, int acc)
{
	if(n == 0)
		return acc;
	become pong(n-1, acc+2);
}

int
pong(int n, int acc)
{
	if(n == 0)
		return acc;
	become ping(n-1, acc+1);
}

double
scale(int n, double x)
{
	if(n == 0)
		return x;
	become scale(n-1, x*1.0000001);
}

void
main(void)
{
	int r;

	r = 0;
	if(count(20000000, 0) != 20000000)
		r = r | 1;
	if(ping(10000000, 0) != 15000000)
		r = r | 2;
	if(scale(10, 1.0) < 1.0000009)
		r = r | 4;
	exit(r);
}
