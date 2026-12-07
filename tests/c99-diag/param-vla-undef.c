/* Must be rejected: array dim names an undeclared identifier. */
int f(int n, int a[m])
{
	return a[0] + n;
}
