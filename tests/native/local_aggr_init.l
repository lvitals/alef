/* A `{...}`-list LOCAL (automatic) initializer - lcode.c's own real
 * trigger, `static const expdesc ef = {VKINT, {0}, NO_JUMP, NO_JUMP};`
 * (Lua's own lcode.c, line 1677/1690).
 *
 * Two front-end bugs stacked here, both now fixed:
 *
 * 1. parl.y's own `ivardecl` rule never seeded the initializer's `->t`
 *    with the declared variable's own type before typechecking it -
 *    unlike ORET's own established pattern for a `return` statement
 *    with a real tuple/aggr expression. Without that seed, type.c's
 *    own `case OILIST` had no target type with real members to match
 *    against, and fell through to the generic "guess tuple" path
 *    (tupleof()) instead - producing "incompatible types: AGGR ef = T".
 *
 * 2. decl.c's own `localinit()` simply diagnosed ANY `{...}`-list
 *    local initializer as unsupported. Now it expands one into real
 *    per-member assignment code, walking the initializer's own
 *    already-type-checked element list IN PARALLEL with the declared
 *    type's own member list (tasgninit()'s own TAGGREGATE/TUNION/TADT
 *    traversal, in init.c, already validated this pairing - this is
 *    just turning that validation into real stores).
 *
 * Expected: 1+2+4+8 = 15, all four members correctly assigned. */
extern void exit(int);

typedef struct
{
	int kind;
	int info;
	int t;
	int f;
} expdesc;

void main(void)
{
	expdesc ef = {7, 0, -1, -2};
	int r;

	r = 0;
	if(ef.kind == 7)
		r = r + 1;
	if(ef.info == 0)
		r = r + 2;
	if(ef.t == -1)
		r = r + 4;
	if(ef.f == -2)
		r = r + 8;
	exit(r);
}
