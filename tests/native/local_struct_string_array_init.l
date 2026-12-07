/* A string literal used as a designated character-array member initializer
 * must copy its bytes.  It must not be converted to boolean 1. */
extern void exit(int);

typedef struct {
	char data[6];
	long len;
} Cell;

void main(void)
{
	Cell c = { .data = "X", .len = 7 };

	if(c.data[0] != 'X')
		exit(1);
	if(c.data[1] != 0)
		exit(2);
	if(c.len != 7)
		exit(3);
	exit(0);
}
