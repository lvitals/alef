/* A `{...}`-list LOCAL initializer where one member is ITSELF a
 * nested aggregate (a union-in-struct here, matching lcode.c's own
 * real `expdesc.u` field) - `expdesc ef = {7, {0}, -1, -2};`.
 *
 * decl.c's own `expandinit()` (new, recursive) has to fan out one
 * level deeper for the `{0}` member instead of handing a still-raw
 * OILIST straight to a plain OASGN - a bare OILIST is a syntax shape,
 * not a real rvalue, and a plain OASGN there typechecked as
 * "incompatible types: UNION u = TZ" before this fix. Every fan-out
 * dupn()s its own base fresh per child, so no synthesized ODOT is
 * ever reachable from two different parents in the final tree (which
 * would get it destructively typechecked twice - see the note in
 * decl.c next to expandinit()/localinit()).
 *
 * Expected: 1+2+4+8 = 15, all four checks (including the nested
 * union member) correct. */
extern void exit(int);

typedef struct
{
	int kind;
	union
	{
		int ival;
		long nval;
	} u;
	int t;
	int f;
} expdesc;

void main(void)
{
	expdesc ef = {7, {0}, -1, -2};
	int r;

	r = 0;
	if(ef.kind == 7)
		r = r + 1;
	if(ef.u.ival == 0)
		r = r + 2;
	if(ef.t == -1)
		r = r + 4;
	if(ef.f == -2)
		r = r + 8;
	exit(r);
}
