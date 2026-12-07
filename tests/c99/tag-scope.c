/* Inner-block tag hides an outer tag of the same spelling. */
struct T { int x; };
int main(void)
{
	struct T { int y; };
	struct T t;
	t.y = 2;
	return t.y != 2;
}
