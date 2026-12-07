/* Writing a member of a const aggregate must be rejected. */
typedef struct { int a; } S;

int
main(void)
{
	const S s = { .a = 1 };
	s.a = 2;
	return s.a;
}
