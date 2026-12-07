/* Alef: while, ++/--, compound assignment through a pointer, !, ||. */
int
count(byte *s, int lim)
{
	int n;

	n = 0;
	while(*s != 0 && n < lim) {
		if(!(*s == ' ' || *s == '\t'))
			n++;
		s++;
	}
	return n;
}

void
scale(int *v, int k)
{
	*v *= k;
	*v >>= 1;
	--*v;
}
