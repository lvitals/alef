/* A `{...}`-list global initializer with more than one distinct
 * value - lcode.c's own real trigger, `lopnames.h`'s `const char
 * *const opnames[] = { "MOVE", "LOADK", ..., NULL };` (Lua's own
 * opcode-name table) - six_global()'s own header already flagged this
 * shape as "needs more than one call here and isn't wired up yet".
 *
 * countinitlist()/writeinitlist() (new) walk the initializer's own
 * OLIST chain (the exact same left-nested shape this session's own
 * nlstmnt tuple fix and collectcases() already walk) to size the
 * zero-bracket array from its real element count, then lay out each
 * element - a string literal's own real address (globalinitval(),
 * reusing strinit()/stringaddr(), exactly like the single-string
 * `char *p = "text";` case already did) or a plain scalar constant.
 *
 * Checks each string's own first few characters directly through its
 * own array-indexed element (`names[i][j]`) - NOT combined into one
 * large nested `r + (...)*N` expression the way an earlier version of
 * this test was, which turned out to hit a real, SEPARATE register-
 * allocation bug (three-plus live pointers across nested arithmetic -
 * reproduces even with plain string-literal locals, nothing to do
 * with global arrays at all - see the current implementation's own note on it,
 * deliberately left for later, out of scope here).
 * Expected: (0)+(2)+(4)+(8)=... all four true -> 15. */
extern void exit(int);

const char *const names[] = {
	"MOVE",
	"LOADK",
	"GETGLOBAL"
};

void main(void)
{
	int r0, r1, r2, r3;

	r0 = names[0][0] == 'M';
	r1 = names[0][3] == 'E';
	r2 = names[1][4] == 'K';
	r3 = names[2][0] == 'G';

	exit(r0 + r1*2 + r2*4 + r3*8);
}
