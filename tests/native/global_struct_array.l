/* A global ARRAY of anonymous STRUCTS, each element its own nested
 * `{...}` initializer - lparser.c's own real trigger, unmodified Lua
 * 5.4: `static const struct { lu_byte left; lu_byte right; }
 * priority[] = { {10,10}, {11,11}, ... };` (its own binary-operator
 * priority table), indexed and member-accessed together
 * (`priority[op].left`), the ACTUAL shape real Lua code uses it
 * through (never a bare, un-indexed struct-typed global on its own).
 *
 * writeinitlist()'s own scalar-only element handling (used since the
 * earlier `global_array_strings.l`/`sized_global_array.l` fixes)
 * couldn't handle an element that's ITSELF a nested `{...}` list - a
 * real, separate gap. Fixed with a new, general writeinit() (native.c)
 * that recurses member-by-member (MCOMPLEX: `t->next` then
 * `->member`, skipping TFUNC "members" - the exact same traversal
 * decl.c's own expandinit() already uses for a LOCAL aggregate
 * initializer) or element-by-element (TARRAY) whenever an element is
 * itself an OILIST, writing straight into `data[]` instead of
 * emitting store instructions.
 *
 * Also added, along the way: a plain (non-array) global struct/union/
 * adt now gets a real data-segment slot too (`writeinit()`'s own
 * single-element entry point, reused) - a genuinely separate, pre-
 * existing gap found while testing this fix (six_global() never had
 * ANY path for a struct-typed global before, tagged or anonymous,
 * confirmed unrelated to whether it's inside an array) - though
 * READING/WRITING one of those through a bare `.member` access
 * (never through an array index first) still has its own, separate,
 * not-yet-needed gap, deliberately left alone (see the current implementation).
 *
 * Expected: getleft(0) reads priority[0].left = 10 through a real
 * function call (exercising array-index + member access together,
 * not just a compile-time-foldable constant); priority[1].right = 12
 * read directly. 10 + 12 = 22. */
extern void exit(int);

static const struct
{
	int left;
	int right;
} priority[] = {
	{10, 10}, {11, 12}
};

int getleft(int op)
{
	return priority[op].left;
}

void main(void)
{
	int r;

	r = getleft(0) + priority[1].right;
	exit(r);
}
