/* A global array's own initializer can take the ADDRESS of an EARLIER
 * sibling element in the very same array (real C, a link-time
 * constant/relocation, not a runtime computation) - real, unmodified
 * trigger: vix/vix-modes.c's own `Mode vix_modes[] = { ..., .parent =
 * &vix_modes[VIX_MODE_VISUAL], ... };`.
 *
 * Two real bugs found and fixed together to get here:
 *
 *  1. Front-end: `pushdcl()` for a top-level declarator only ever ran
 *     AFTER its own initializer had already been fully parsed, so
 *     `elems` inside its own initializer list resolved as "undefined
 *     variable" - the same class of bug already fixed for LOCAL
 *     declarations via `curdecltype` (globl.h's own note has the
 *     full story), now extended to cover the GLOBAL `decl: tname
 *     vardecllist ';'` grammar rule too (parl.y's own `tname` action
 *     note has the full story, including the real false-positive
 *     regression this same fix's first version caused and fixed -
 *     `inaggrbody()` - before this test was added).
 *
 *  2. Native backend (alef-cc/arch/amd64/native.c): once the front-end correctly
 *     resolved the reference, `&elems[0]` reached `globalinitval()`
 *     as a bare `OADD(OADDR(ONAME), OCONST)` (real C array indexing
 *     on a global lowers to pointer arithmetic) with no way to carry
 *     the constant BYTE OFFSET through to link time - `Obj6Reloc`'s
 *     new `addend` field (its own note in obj6.h) is exactly that.
 *
 * Expected: exit(0) - every self-referencing pointer resolves to the
 * correct sibling element's real address. */
extern void exit(int);

struct Elem {
	int id;
	struct Elem *parent;
};

struct Elem elems[] = {
	{ .id = 0, .parent = 0 },
	{ .id = 1, .parent = &elems[0] },
	{ .id = 2, .parent = &elems[1] },
};

void
main(void)
{
	if (elems[0].parent != 0)
		exit(1);
	if (elems[1].parent != &elems[0])
		exit(2);
	if (elems[2].parent != &elems[1])
		exit(3);
	if (elems[2].parent->id != 1)
		exit(4);
	if (elems[2].parent->parent->id != 0)
		exit(5);

	exit(0);
}
