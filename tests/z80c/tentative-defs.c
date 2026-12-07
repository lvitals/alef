/*
 * C tentative definitions: a declaration without a value may come
 * before or after the one that gives the object its value or its size,
 * and an incomplete array is completed later (musl's towctrans tables).
 * expect: 0
 */
static const unsigned char tab[];
static int x;
int y;
static int z = 3;
static int z;
static int x = 5;
static const unsigned char tab[] = {1, 2, 3};
int y;

int main(void)
{
	if(tab[2] != 3)
		return 1;
	if(x != 5)
		return 2;
	if(y != 0)
		return 3;
	if(z != 3)
		return 4;
	y = 7;
	return y == 7 ? 0 : 5;
}
