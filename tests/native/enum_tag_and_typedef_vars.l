/* Variables declared through BOTH the bare tag syntax (`enum Foo x;`)
 * and the typedef-alias syntax (`Foo y;`) after the same split
 * tag+typedef declaration (enum_split_tag_typedef.l) - both spellings
 * must resolve to the identical underlying int-sized type.
 *
 * Expected: exit(42) (2 + 2 == 4, mapped to 42). */
extern void exit(int);

enum Foo {
	FOO_A,
	FOO_B,
	FOO_C
};
typedef enum Foo Foo;

void main(void)
{
	enum Foo x;
	Foo y;

	x = FOO_C;
	y = FOO_C;
	exit((int)x + (int)y == 4 ? 42 : 1);
}
