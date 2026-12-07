/* A LOCAL (automatic) struct whose only member is itself an ARRAY,
 * short-brace zero-initialized - `mbstate_t ps = {0};`, vix/'s own
 * real, unmodified trigger (text-util.c's own `mbrtowc()`-adjacent
 * code, `mbstate_t` a real glibc opaque type shimmed here as `{ long
 * opaque[2]; }`).
 *
 * Two real bugs stacked here, both now fixed:
 *
 * 1. decl.c's own expandinit() only ever ran its array-expansion loop
 *    when the initializer was already an OILIST - a bare scalar `0`
 *    reaching it with the TARGET type TARRAY (short-braced) fell
 *    through to a generic scalar OASGN instead, trying to assign a
 *    whole array as one value ("not an l-value", arrays being non-
 *    modifiable lvalues in real C too).
 *
 * 2. Once (1) was fixed and the array-expansion loop ran, it only
 *    ever built real assignments for the EXPLICIT elements given
 *    (real C99's own short-brace rule - 6.7.9p21 - implicitly zero-
 *    fills the rest) - `opaque[1]` was left completely untouched
 *    (whatever garbage already sat on the stack), not zeroed.
 *
 * 3. Fixing (2) exposed a THIRD, genuinely separate, pre-existing bug:
 *    `dupn()`'s own shallow copy (misc.c) isn't enough once `field`
 *    is itself a multi-level chain (here, `ps.opaque`, an ODOT) and
 *    MORE THAN ONE element needs to be built from it - every such
 *    shallow copy still shares the exact same `ps` grandchild, and
 *    typechecking the FIRST element's own array-decayed address
 *    destructively rewrites that SHARED node in place (tydot()'s own
 *    documented behavior, type2.c), corrupting the SECOND element's
 *    own copy too ("incompatible type: *LINT.opaque" - `ps.opaque`
 *    itself coming out decayed to a bare pointer by the time the
 *    second element's own address is computed). decl.c's new
 *    dupchain() (a full, recursive deep copy, not just the top node)
 *    is what a nested chain with more than one real child actually
 *    needs - a plain top-level array's own `field` (a bare ONAME leaf,
 *    every OTHER native-backend test's own real shape) never needed
 *    this at all, which is why this exact combination - an array
 *    NESTED inside a struct, short-braced with fewer elements than
 *    its own real size - was the one real shape that could reach it.
 *
 * Also exercises the SAME struct's compound-literal reassignment
 * (`ps = (mbstate_t){0};`, vix/'s own real second trigger, same file)
 * re-zeroing an already-corrupted value.
 *
 * Expected: exit(0) - every check passes. */
extern void exit(int);

typedef struct
{
	long opaque[2];
} mbstate_t;

void main(void)
{
	mbstate_t ps = {0};

	if(ps.opaque[0] != 0)
		exit(1);
	if(ps.opaque[1] != 0)
		exit(2);

	ps.opaque[0] = 111;
	ps.opaque[1] = 222;

	ps = (mbstate_t){0};

	if(ps.opaque[0] != 0)
		exit(3);
	if(ps.opaque[1] != 0)
		exit(4);

	exit(0);
}
