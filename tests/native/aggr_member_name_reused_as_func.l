/* A struct MEMBER name reused later as a top-level FUNCTION name -
 * real, unmodified trigger self-hosting this project's own compiler
 * through itself: alef-cc/parl.h's own `uchar align;` (a Type struct
 * member) followed later by alef-cc/globl.h's own real, unrelated `ulong
 * align(ulong, Type*);` top-level prototype - same spelling, two
 * completely unrelated symbols.
 *
 * A regression this same session's own global-self-reference fix
 * (parl.y's `tname` action, `curdecltype`) first introduced and then
 * fixed: `tname`'s new curdecltype-setting side effect ran for EVERY
 * top-level `tname` reduction, member declarations included (a
 * struct/union/adt body's own `memberlist` reuses the identical
 * `decl: tname vardecllist ';'` rule, at the same `Scope == 0`) -
 * `ivardecl`'s own mid-rule action then registered a permanent,
 * never-cleaned `istemp` placeholder Tinfo under the member's Sym
 * (aggregate members are never "finalized" via atinfo()/pushdcl() the
 * way a real variable is), left sitting there when the real, unrelated
 * top-level function of the same name tried to register against that
 * same Sym - funproto()'s own "redeclared as prototype" false
 * positive. Fixed via `!inaggrbody()` (lex.c).
 *
 * Expected: exit(0) - the member and the unrelated function of the
 * same name both work, and the compile itself must not diagnose a
 * bogus redeclaration (which would fail this test at the `alefc -6`
 * step, before the binary even runs). */
extern void exit(int);

struct Pair {
	int x;
	int scale;
};

int
scale(int v, int by)
{
	return v * by;
}

void
main(void)
{
	struct Pair p;

	p.x = 3;
	p.scale = 4;

	if (scale(p.x, p.scale) != 12)
		exit(1);

	exit(0);
}
