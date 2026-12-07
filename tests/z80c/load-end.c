/* __load_end, the first byte past the program's image, is defined in an
 * image linked at an address (--org) too: past the code and the data
 * expect: 0
 */
extern char __load_end;
static const char text[] = "in the image";
static char data[4] = { 1, 2, 3, 4 };

int
main(void)
{
	if(&__load_end <= (char*)main || &__load_end <= text || &__load_end <= data + 3)
		return 1;
	return 0;
}
