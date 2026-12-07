/* first() selects one archive member; that member's relocation then
 * requires second() from another member in the same archive. */
extern int first(void);
extern void _exit(int);	/* no libc here: alef-cc lowers _exit to exit_group(2) */

void main(void)
{
	_exit(first());
}
