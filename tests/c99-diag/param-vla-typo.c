/* Must be rejected: typo in a parameter array dimension. */
int f(int n, int a[n + typo])
{
	return a[0] + n;
}
