/* `enum Tag {...}; typedef enum Tag Alias;` - tag spelling and
 * typedef-alias spelling genuinely DIFFERENT (unlike
 * enum_split_tag_typedef.l's own same-spelling idiom), each naming its
 * own, separate symbol-table entry. Both `enum Tag` and bare `Alias`
 * must resolve to the identical underlying int-sized type.
 *
 * Expected: exit(42) (1 + 1 == 2, mapped to 42). */
extern void exit(int);

enum Tag {
	TAG_A,
	TAG_B
};
typedef enum Tag Alias;

void main(void)
{
	enum Tag a;
	Alias b;

	a = TAG_B;
	b = TAG_B;
	exit((int)a + (int)b == 2 ? 42 : 1);
}
