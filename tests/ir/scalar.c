/* Loops, continue, short-circuit, switch fall-through, calls, ternary. */
int g;

static int sq(int x) { return x * x; }

int sum(int n)
{
	int i, s = 0;

	for(i = 0; i < n; i++) {
		if(i % 3 == 0 && i != 6)
			continue;
		s += sq(i);
	}
	while(s > 1000)
		s -= 7;
	switch(n) {
	case 1: s++; break;
	case 2: s = -s;
	default: g = s;
	}
	return s ? s : (unsigned)n >> 1;
}
