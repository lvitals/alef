/* C11 _Static_assert at file, block and member scope; _Alignof / __alignof__ */
struct S { char c; long l; };
struct T { char a, b; };
struct M { int a; _Static_assert(sizeof(int) == 4, "int is four bytes"); };

_Static_assert(sizeof(int) == 4, "int is four bytes");
_Static_assert(sizeof(long) == 8, "long is eight bytes");
_Static_assert(sizeof(struct S) == 16, "S layout");

int main(void)
{
	long x;
	_Static_assert(sizeof(char) == 1, "char");
	if(_Alignof(int) != 4) return 1;
	if(_Alignof(struct S) != 8) return 2;
	if(_Alignof(struct T) != 1) return 3;
	if(__alignof__(x) != 8) return 4;
	if(_Alignof(double) != 8 || _Alignof(char *) != 8) return 5;
	return 0;
}
