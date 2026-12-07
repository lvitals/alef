/* Real calls between user-defined functions - docall()'s push/pop/
 * CALL argument-passing sequence, and a function actually returning a
 * value through RAX/ORET's epilogue jump. */
extern void exit(int);

int
add(int a, int b)
{
	return a + b;
}

int
square(int x)
{
	return x * x;
}

void
main(void)
{
	int r;

	r = add(3, 4);
	r = square(r);
	exit(r);
}
