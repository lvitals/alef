/* Real C's usual arithmetic promotion applies to a compound
 * assignment's own LVALUE too, not just its operands - a real bug
 * found bisecting real lapi.c/ltable.h: `invalidateTMcache(t)`
 * expands to `(t)->flags &= cast_byte(~maskflags)`, `flags` a real
 * `lu_byte` (1-byte) field accessed through a pointer. type.c wraps
 * that lvalue in `OCONV(OIND(...))` (widening the read to `int` for
 * the operation, exactly like an ordinary VALUE read already gets -
 * this session's own promote_dirty_reg.l fix) - the compound-
 * assignment code's old "only a bare ONAME/OIND lvalue" check had
 * never seen through that wrapper, and rejected it outright:
 * "atribuição composta só para uma variável local simples, global, ou
 * dereferência de ponteiro".
 *
 * Fixed by unwrapping OCONV to find the REAL storage location and
 * its REAL (narrow) width, while still running the actual operation
 * at the PROMOTED width - operating wide then storing only the low
 * `storewidth` bytes gives the exact same result a genuinely narrow
 * op would have, for +/-/*, the bitwise family, AND shifts alike
 * (two's-complement arithmetic has this property once the widening
 * itself was done correctly).
 *
 * addbyte: *p += 200 through a `byte*` - byte 55 + 200 = 255 (still
 * fits, confirms the widen-then-narrow math is exact, not merely
 * "close").
 * shiftshort: *p <<= 3 through a `short*` - both the lvalue-decay
 * AND the CL-fixed-register shift bookkeeping (ORSHEQ/OLSHEQ's own
 * separate case) at once.
 * Expected: (255==255) + (800==800)*2 = 3. */
extern void exit(int);

void
addbyte(byte *p)
{
	*p += 200;
}

void
shiftshort(short *p)
{
	*p <<= 3;
}

byte gb;
short gs;

void main(void)
{
	int r1, r2;

	gb = 55;
	addbyte(&gb);
	r1 = (gb == 255);

	gs = 100;
	shiftshort(&gs);
	r2 = (gs == 800);

	exit(r1 + r2*2);
}
