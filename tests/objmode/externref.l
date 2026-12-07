/* No `main` here at all - genuinely a library file, same shape as
 * real lapi.c: it only DECLARES `shared_counter`/`helper` (`extern`,
 * defined somewhere else) and USES them, never defines either. Proves
 * `alefc -6 -o *.o` (native.c's six_object() - see its own header)
 * compiles this REAL, genuinely cross-file shape into an object file
 * instead of failing the way a standalone-executable compile still
 * correctly does for the same source (see run-object-tests.sh's own
 * check of THAT failure too). */
extern int shared_counter;
extern int helper(int);

int
uses_extern(int x)
{
	return helper(x) + shared_counter;
}

static int
hidden(int x)
{
	return x * 3;
}

int
calls_hidden(int x)
{
	return hidden(x) + 1;
}
