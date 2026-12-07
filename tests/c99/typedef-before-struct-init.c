/* A typedef naming a struct before the struct is defined (musl's
 * `typedef struct _IO_FILE FILE;`) must still allow brace initialisation of
 * locals declared with it, designated or positional. */
typedef struct T FILE;
struct T {
	int lbf;
	int b;
};

int
main(void)
{
	FILE f = { .lbf = 3, .b = 4 };
	FILE g = { 5, 6 };

	return f.lbf + f.b + g.b == 13 ? 0 : 1;
}
