/* An anonymous struct/union given a storage-class/qualifier PREFIX -
 * lparser.c's own real trigger, unmodified Lua 5.4: `static const
 * struct { lu_byte left; lu_byte right; } priority[] = {...};` (its
 * own binary-operator priority table). `decl`'s own `typespec
 * vardecllist ';'` alternative (parl.y) previously had NO way to
 * accept a leading storage class at all - only a completely bare
 * `struct {...} name;` ever parsed.
 *
 * Fixed by requiring `sclass` (already used identically by `tname`'s
 * own `sclass xtname`) ahead of `typespec` - NOT as a second,
 * alternative rule alongside the bare one (genuinely ambiguous:
 * `sclass` reduces from empty, so a bare `Taggregate`/`Tunion`
 * lookahead couldn't tell "reduce sclass then start this rule" from
 * "shift Taggregate directly for the pre-existing OPAQUE forward-
 * declaration rule, `Taggregate Tid ';'`" - confirmed via yacc's own
 * -Wcounterexamples, 32 real shift/reduce conflicts). Fixed by making
 * `sclass` the ONLY entry point (already correctly handles the no-
 * qualifier case via its own empty base rule) and pulling the
 * opaque-forward-declaration rules through the SAME `sclass` prefix
 * too, so every Taggregate/Tunion-starting `decl` alternative agrees
 * on where the ambiguity-free decision point is.
 *
 * A real, separate null-pointer crash this session found testing this
 * exact grammar change against real Alef source (libalef/std/rand.l's own
 * `enum { LEN = 607, ... };`): buildtype() deliberately never sets
 * `->t` for a real OSETDECL (Tset/`enum` - a bare enum declares a
 * group of individually-typed constants, no single aggregate Type a
 * storage class could mean anything on) - the new code's own
 * `$2->t->class = $1` unconditionally dereferenced that nil `->t` and
 * segfaulted the compiler itself. Fixed by guarding that assignment.
 *
 * Deliberately a POINTER to the anonymous struct here, not a plain
 * struct-by-value global: a genuinely SEPARATE, pre-existing native-
 * backend gap (global struct-typed variables, tagged or anonymous,
 * with or without an initializer, were never actually wired up in
 * six_global() - confirmed unrelated to this fix by reproducing the
 * identical failure with an ORDINARY named-tag struct global too) -
 * out of scope here, tracked separately.
 *
 * Expected: ptr starts null (+1), then non-null after assignment
 * (+2) -> 3. */
extern void exit(int);

static const struct
{
	int left;
	int right;
} *ptr;

void main(void)
{
	int r;

	r = 0;
	if(ptr == 0)
		r = r + 1;
	ptr = (void*)1;
	if(ptr != 0)
		r = r + 2;
	exit(r);
}
