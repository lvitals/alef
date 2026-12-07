/* Member whose name equals a typedef for its own struct. */
typedef struct bar bar;
struct bar { int bar; };
int main(void)
{
	bar b;
	b.bar = 1;
	return b.bar != 1;
}
