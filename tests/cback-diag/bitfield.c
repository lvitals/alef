/* the C backend has no bitfields: an error, not a 0 in their place */
struct S { unsigned a : 3; } s = { 5 };

int
main(void)
{
	return s.a - 5;
}
