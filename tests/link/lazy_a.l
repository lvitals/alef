/* Only needed() should be extracted from lazy.a. The archive's other
 * member deliberately defines a second main; eager extraction would
 * fail with a duplicate-definition diagnostic before this can run. */
extern int needed(void);
extern void _exit(int);	/* no libc here: alef-cc lowers _exit to exit_group(2) */

void main(void)
{
	_exit(needed());
}
