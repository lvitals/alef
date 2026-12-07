/* Member access directly on a compound literal: `(T){...}.m`, as musl's
 * crypt_blowfish does for its endianness probe. */
struct U { int i; char c; };

int
main(void)
{
	int a = (struct U){3, 4}.c;
	int b = (union { int i; char c; }){5}.i;

	if ((union { int i; char c; }){1}.c)
		a++;
	return a + b == 4 + 1 + 5 ? 0 : 1;
}
