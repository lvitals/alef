/* Assignment to a const object must be rejected. */
int
main(void)
{
	const int x = 1;
	x = 2;
	return x;
}
