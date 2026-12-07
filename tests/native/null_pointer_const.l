/* Real C's null-pointer-constant rule: a plain, uncast integer literal
 * `0` (not Alef's own `nil` keyword, and not the `NULL` macro either -
 * both of THOSE already carry TIND type by construction, so they
 * already worked) implicitly converts to a null pointer of any
 * pointer type, in `return`/assignment/global-initializer/comparison
 * contexts alike - lgc.c's own real trigger (unmodified Lua 5.4),
 * `default: lua_assert(0); return 0;` inside a function declared to
 * return `GCObject **`.
 *
 * isnullconst() (type.c, new) recognizes this - a plain OCONST of any
 * INTEGER type (MINTEGRAL, excluding float) with value 0 - checked as
 * its own alternative to typeval()/promote() failing, the same way
 * isnil() already is at each site for Alef's own `nil` (a different,
 * already-TIND-typed literal shape). Wired into: ORET (`return 0;`),
 * OASGN (`p = 0;`), init.c's tasgninit() scalar case (`T *p = 0;`, a
 * global or local-aggregate-member initializer), and OEQ/ONEQ
 * (`p == 0`/`p != 0` - logtype[TIND] only has a TIND-vs-TIND entry,
 * so a bare int 0 on either side used to fail there too, unlike `p ==
 * NULL`, which already worked since NULL/nil is already TIND-typed).
 *
 * Expected: makeit(1) returns &s1 (non-null, +1); makeit(9) hits the
 * `default: return 0;` branch (null, +2); a local `p = 0;` compares
 * equal to 0 (+4); the global `g = 0;` initializer also compares
 * equal to 0 (+8). Total 15. */
extern void exit(int);

struct S { int v; };

struct S *g = 0;

struct S *makeit(int which)
{
	static struct S s1, s2;

	switch(which){
	case 1:
		return &s1;
	case 2:
		return &s2;
	default:
		return 0;
	}
}

void main(void)
{
	struct S *p;
	int r;

	r = 0;
	p = makeit(1);
	if(p != 0)
		r = r + 1;
	p = makeit(9);
	if(p == 0)
		r = r + 2;
	p = 0;
	if(p == 0)
		r = r + 4;
	if(g == 0)
		r = r + 8;
	exit(r);
}
