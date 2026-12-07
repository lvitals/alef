/* sizeof/_Alignof are size_t: unsigned and pointer-wide, also at run time (VLA). */
static int vla(int n)
{
	char a[n];
	return sizeof a - (n + 1) > 0 && sizeof(char[n]) - (n + 1) > 0;
}
int main(void)
{
	int x;
	if(!(sizeof(char) - 2 > 0))
		return 1;
	if(!(sizeof x - 64 > 0))
		return 2;
	if(!(_Alignof(char) - 2 > 0))
		return 3;
	if(sizeof(sizeof(int)) != sizeof(void *))
		return 4;
	if(sizeof(char) - 2 != (__typeof__(sizeof 0))-1)
		return 5;
	if(!vla(3))
		return 6;
	if(sizeof(char[3]) / -1 != 0)	/* -1 converts to SIZE_MAX */
		return 7;
	return 0;
}
