/* Parameter scope: later array dims may name earlier parameters. */
int f(int n, int a[n])
{
	return a[0] + n;
}
int g(int n, int m, int a[n * m])
{
	return a[0] + n + m;
}
int main(void)
{
	int x[2] = {10, 20};
	return f(2, x) != 12 || g(1, 1, x) != 12;
}
