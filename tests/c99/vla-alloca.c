/* C99 VLA - musl vfprintf fmt_fp pattern */
static int sum(int n)
{
	int big[n];
	int i, s;

	s = 0;
	for(i = 0; i < n; i++)
		big[i] = i + 1;
	for(i = 0; i < n; i++)
		s += big[i];
	return s == (int)(sizeof(big) / sizeof(*big)) * (n + 1) / 2 ? s : -1;
}
int main(void)
{
	return sum(5) == 15 ? 0 : 1;
}
