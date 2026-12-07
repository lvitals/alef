/* An unsized array is sized by the greatest designated index plus one,
 * including holes.  The following global caught the native backend placing
 * another object inside the missing tail of the first array. */
int values[] = {
	[0] = 3,
	[7] = 39,
};
int guard = 91;

int
main(void)
{
	if(sizeof(values) != 8 * sizeof(int))
		return 1;
	if(values[7] != 39)
		return 2;
	if(guard != 91)
		return 3;
	return 0;
}
