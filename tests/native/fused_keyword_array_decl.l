/* Regression test pinning the EXACT real bug the `uint`-collision fix
 * (see `multiname_typedef.l`, this same directory) introduced and
 * then fixed in the same session: Alef's own native fused type
 * keyword (`uint`) used NORMALLY as a type - not as a colliding
 * declarator name at all - immediately followed by a real declarator
 * name and array brackets (`uint rng_vec[LEN];`, `libalef/std/rand.l`'s
 * own real, unmodified trigger).
 *
 * The first version of the `uint`-as-identifier fix lived in its own
 * separate lookahead block, peeking ahead independently of the
 * PRE-EXISTING type-keyword lookahead block right after it (the one
 * `check`'s own fix already lives in) - both blocks called
 * `nextraw()` and wrote `pushtok[0]` unconditionally, so for any
 * `uint` NOT immediately followed by `,`/`;` (i.e. ordinary,
 * legitimate use - the vast majority), the first block's own peeked
 * token got silently overwritten and lost by the second block's own,
 * separate peek. `uint x;` alone "worked" (the lost token happened to
 * be `;`, indistinguishable from success) - `uint x[3];` did not (the
 * declarator's own NAME vanished, surfacing as a confusing "syntax
 * error near symbol '3'" instead of anywhere near the real
 * corruption). Caught by `make test` itself (`libalef/std/rand.l`
 * failing to compile) before ever reaching this dedicated test.
 *
 * Expected: 42 - the array is declared, written, and read back
 * correctly. */
enum
{
	LEN = 4
};

extern void exit(int);

intern uint rng_vec[LEN];

void main(void)
{
	int i;

	for(i = 0; i < LEN; i++)
		rng_vec[i] = i;
	exit(rng_vec[0] + rng_vec[1] + rng_vec[2] + rng_vec[3] + 36);
}
