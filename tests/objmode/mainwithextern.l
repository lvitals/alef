/* Same idea as externref.l, but WITH `main` - proves six_finish()'s
 * OTHER path (a non-".o" output - a standalone executable) still
 * correctly REFUSES an unresolved external reference instead of
 * silently emitting a broken binary, exactly as before this session -
 * see native.c's own six_finish() header on why a self-contained
 * executable can't leave anything for a nonexistent link step to
 * finish. run-object-tests.sh checks THIS file only ever compiles to
 * a real object (".o" output), never directly to an executable. */
extern int shared_counter;

void main(void)
{
	shared_counter = 1;
}
