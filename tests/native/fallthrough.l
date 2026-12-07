/* No explicit exit() call - falling off the end of main must still
 * terminate cleanly (status 0), standing in for the real runtime's
 * implicit terminate() (see native.c's own note in six_func()). The
 * computed value itself is deliberately never used or observed. */
void
main(void)
{
	int x;

	x = 100 - 58;
}
