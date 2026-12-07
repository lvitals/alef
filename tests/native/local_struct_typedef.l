/* A LOCAL struct/union/adt/enum TYPE definition (a real body,
 * `{ members }` - not just a reference to one already declared) as
 * its own statement - lstrlib.c's own real trigger, unmodified Lua
 * 5.4:
 *   static KOption getoption (Header *h, const char **fmt, size_t *size) {
 *     struct cD { char c; union { LUAI_MAXALIGN; } u; };
 *     ...
 *   }
 * (a dummy local struct used only for its own `sizeof`/alignment, no
 * instances declared alongside its own definition at all).
 *
 * `nlstmnt`'s own `sclass xtname vardecllist ';'` alternative (this
 * session's own earlier mixed-declarations fix) only covers
 * REFERENCING an existing type (`xtname` has no alternative for
 * DEFINING a new struct/union/adt/enum's own body) - this shape
 * reached `nlstmnt` with no match at all.
 *
 * Fixed with a new `sclass typespec vardecllist ';'` alternative,
 * mirroring `decl`'s own top-level rule of the same shape exactly
 * (`buildtype()`/optional storage-class assignment), except using
 * `pushdcl()`/`localinit()` afterward instead of `simpledecl()` - the
 * same local-scope handling every other declaration alternative in
 * this rule already uses. `typespec` itself (not a narrower slice of
 * it) is safe to add here: its own type-DEFINING alternatives
 * (`Taggregate`/`Tunion`/`Tadt`/`Tset`, all it takes to satisfy this
 * shape) start with distinct keyword tokens that never overlap with
 * `expr`'s own first-set - confirmed via `yacc -y -d`, unchanged
 * `%expect 2`.
 *
 * Expected: the type is usable for both `sizeof` (+1) and a real
 * instance declared right after it, in the SAME block (+5, `x.c`) -
 * 6. */
extern void exit(int);

void main(void)
{
	struct cD { char c; union { long l; double d; } u; };
	int r;

	r = 0;
	if(sizeof(struct cD) > 1)
		r = r + 1;
	struct cD x;

	x.c = 5;
	r = r + x.c;
	exit(r);
}
