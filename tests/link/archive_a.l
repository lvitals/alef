/* Same shape as call_a.l/call_b.l, but linked through a real ar(1)
 * archive (archive_b.l's own .o bundled into a .a, same as
 * lua/liblua.a) instead of a bare .o on 6l's own command line -
 * exercises 6l's readarchive()/GNU-ar-header parsing specifically.
 * Expected (archive_call.exit): add(3,4)+10 = 17. */
extern int add(int, int);
extern void _exit(int);	/* no libc here: alef-cc lowers _exit to exit_group(2) */

void main(void)
{
	_exit(add(3, 4) + 10);
}
