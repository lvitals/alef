/* `goto`/labeled statements (OGOTO/OLABEL) - ldo.c's own real trigger
 * (unmodified Lua 5.4), a real C error-cleanup `goto` past several
 * statements. Neither node was handled at all in native.c before this
 * fix - gen_stmt()'s own general fallback (for otherwise-unhandled
 * statement shapes) routed a bare OLABEL into gen_expr() as a
 * discarded expression, which crashed the COMPILER ITSELF (a real
 * segfault in isvalisttype(), called on a label's own `->t` - always
 * nil, since a label is a statement, not an expression, and was never
 * typechecked as one).
 *
 * findlabel() (native.c, new) maps a label's own NAME (n->sym - real C
 * labels have no id of their own, just an identifier) to a single,
 * consistent label id, allocated lazily the first time either the
 * OLABEL or an OGOTO referencing it is reached - this is what makes a
 * FORWARD goto (jumping to a label not yet seen, `fail:` below) work
 * correctly, exactly like a BACKWARD one would.
 *
 * Expected: f(5) skips the `fail:` label via a `goto done;` -> 0+1+10
 * = 11 (`r + 1` runs, `r + 100` doesn't); f(-1) takes a forward
 * `goto fail;` -> 0+100+10 = 110 (`r + 1` doesn't run). 11*1000+110 =
 * 11110; 11110 mod 256 = 102. */
extern void exit(int);

int f(int n)
{
	int r;

	r = 0;
	if(n < 0)
		goto fail;
	r = r + 1;
	goto done;
fail:
	r = r + 100;
done:
	r = r + 10;
	return r;
}

void main(void)
{
	int r;

	r = f(5);
	r = r*1000 + f(-1);
	exit(r % 256);
}
