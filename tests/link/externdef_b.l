/* See externdef_a.l. Expected (externdef_a.exit... externdef_call.exit):
 * triple(meaning) = triple(42) = 126. */
extern int meaning;
extern int triple(int);
extern void _exit(int);	/* no libc here: alef-cc lowers _exit to exit_group(2) */

void main(void)
{
	_exit(triple(meaning));
}
