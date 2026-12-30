/* a case label the program computes: an error, not `case 0` */
void
main(void)
{
	int x, y;

	x = 1;
	y = 2;
	switch(x) {
	case y:
		break;
	}
}
