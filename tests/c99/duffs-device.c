/* C99 case labels inside do-while (Duff's device) - musl vfprintf pattern */
static int copy(int n, char *to, char *from)
{
	char *start = to;
	switch (n % 8) {
	case 0: do { *to++ = *from++;
	case 7:      *to++ = *from++;
	case 6:      *to++ = *from++;
	case 5:      *to++ = *from++;
	case 4:      *to++ = *from++;
	case 3:      *to++ = *from++;
	case 2:      *to++ = *from++;
	case 1:      *to++ = *from++;
		} while ((n -= 8) > 0);
	}
	return (int)(to - start);
}
static int vfpat(int t, char *a)
{
	switch (t) {
	case 'm':
		if (1) a[0] = 'm'; else
	case 's':
		a[0] = 's';
		break;
	case 'C':
		if (!t) goto narrow_c;
	narrow_c:
	case 'c':
		a[0] = 'c';
		break;
	default:
		a[0] = '?';
		break;
	}
	return a[0];
}
int main(void)
{
	char buf[16], x[2];
	int n = copy(11, buf, "abcdefghijklmnopqrs");
	buf[n] = 0;
	return n == 11 && buf[0] == 'a' && buf[10] == 'k'
		&& vfpat('m', x) == 'm'
		&& vfpat('s', x) == 's'
		&& vfpat('c', x) == 'c' ? 0 : 1;
}
