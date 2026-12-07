/* Automatic variables with the same spelling in different functions must
 * occupy independent invocation frames, never one file-global backend slot. */
extern void exit(int);

int first(int value)
{
	int local;
	local = value + 1;
	return local;
}

int second(int value)
{
	int local;
	local = value * 2;
	return local;
}

void main(void)
{
	exit(first(20) + second(10) + 1);
}
