/* Pointer subtraction has ptrdiff_t width, not int width (LP64: 8 bytes). */
int main(void)
{
	char a[4];
	char *left = &a[0];
	char *right = &a[3];

	if (sizeof(right - left) != sizeof(long))
		return 1;
	return right - left == 3 ? 0 : 2;
}
