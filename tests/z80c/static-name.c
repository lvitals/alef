/* a static of this file and a global of the same name in another are two
 * objects: each file's references stay with its own (the raw-image link
 * looked the global table up first)
 * expect: 0
 * also: units/static-name-other.c
 */
static char buf[4] = { 1, 2, 3, 4 };
static int count(void) { return 10; }

char *otherbuf(void);
int othercount(void);

int
main(void)
{
	if(otherbuf() == buf || buf[0] != 1)
		return 1;
	if(count() != 10 || othercount() != 20)
		return 2;
	return 0;
}
