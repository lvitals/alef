/* `break`/`continue` in for/while loops - neither existed at all in
 * the native backend before (no case, and no loop pushed any target
 * for them to jump to). Also checks that `continue` re-runs a
 * for-loop's own increment (not skip it) and a do/while's own
 * condition check (not jump straight back to the top, skipping it).
 *
 * loopbreak: sums i=0..4 (breaks at i==5, skips i==2) = 0+1+3+4 = 8.
 * whilecont: sums i=1..5 skipping i==3 (continue BEFORE the add,
 * after the increment) = 1+2+4+5 = 12.
 * dowhilecont: same shape as a do/while, counts down from 5, skips
 * printing at exactly one value via continue - sums 5+4+2+1 = 12
 * (skips 3).
 * Expected: (8==8) + (12==12)*2 + (12==12)*4 = 7. */
extern void exit(int);

int
loopbreak(void)
{
	int i, sum;

	sum = 0;
	for(i = 0; i < 10; i = i + 1){
		if(i == 5)
			break;
		if(i == 2)
			continue;
		sum = sum + i;
	}
	return sum;
}

int
whilecont(void)
{
	int i, sum;

	i = 0;
	sum = 0;
	while(i < 5){
		i = i + 1;
		if(i == 3)
			continue;
		sum = sum + i;
	}
	return sum;
}

int
dowhilecont(void)
{
	int i, sum;

	i = 5;
	sum = 0;
	do{
		if(i == 3){
			i = i - 1;
			continue;
		}
		sum = sum + i;
		i = i - 1;
	}while(i > 0);
	return sum;
}

void main(void)
{
	int a, b, c;

	a = loopbreak();
	b = whilecont();
	c = dowhilecont();
	exit((a==8) + (b==12)*2 + (c==12)*4);
}
