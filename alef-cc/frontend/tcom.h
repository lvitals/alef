
/*
 * Ported from Plan9-Archive/alef sys/src/alef/port/tcom.h: pure data
 * (arithmetic-conversion tables indexed by the Ntype enum from
 * parl.h), no platform dependency. Include after parl.h.
 *
 * One real, pre-existing gap fixed this session, found compiling real
 * C: `moptype`/`logtype`'s own `TFLOAT` row had 0 (invalid) at the
 * `TLINT`/`TLUINT` columns - lmathlib.c's own real trigger,
 * unmodified Lua 5.4, `#define scaleFIG (l_mathop(0.5) /
 * ((Rand64)1 << (FIGS - 1)))` (`Rand64` is `lua_Unsigned`, an
 * unsigned long) - `0.5 / <unsigned long expr>` failed with "bad
 * pointer math FLOAT DIV ULINT". Genuinely asymmetric: the REVERSE
 * direction (`TLINT`/`TLUINT`'s own `TFLOAT` column) was already
 * correctly filled in (8, promoting to `TFLOAT`) - real C arithmetic
 * conversion is symmetric (`a op b` and `b op a` promote to the same
 * type), so this was a genuine data-entry gap in the ORIGINAL Plan9
 * Alef port, not something this port introduced: Alef's own native
 * type system apparently never exercised mixing a `float`-typed value
 * directly with an explicit `long`/`ulong`-typed one, only real C
 * source (which allows it everywhere, implicitly) surfaced it. Both
 * tables' own `TFLOAT` row now matches every other arithmetic-type
 * column already there (8, promoting to `TFLOAT`) at the `TLINT`/
 * `TLUINT` columns too.
 */

/*
 * Type combination tables (usual arithmetic conversions).
 *
 * C99 6.3.1.8: when one operand is signed and the other unsigned, if the
 * unsigned type's rank is less than the signed type's and the signed type
 * can represent every value of the unsigned type, convert the unsigned
 * operand to the signed type.  So `long long` with `unsigned int` /
 * `unsigned short` stays `long long` (signed) - NOT `unsigned long`.
 * The old Plan9 table forced TLUINT for every TLINT×TUINT mix; that made
 * SQLite's SMALLEST_INT64 (`((i64)-1) - (0xffffffff|((i64)…))`) unsigned,
 * so `i64 > SMALLEST_INT64` used jbe and OP_DecrJumpZero never decremented
 * (LIMIT ignored).
 */
char
moptype[Ntype][Ntype] =
{
/*              X   L  UL   I  UI   S  US   C   F   *  CH  []   A   U F() void ADT PLY SCH SF  LF  CL CUL*/
/* TXXX   */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TLINT  */	{0,  1,  2,  1,  1,  1,  1,  1,  8,  9,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,   1,   1},
/* TLUINT */	{0,  2,  2,  2,  2,  2,  2,  2,  8,  9,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,   2,   2},
/* TINT   */	{0,  1,  2,  3,  4,  3,  4,  3,  8,  9,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,  21,  22},
/* TUINT  */	{0,  1,  2,  4,  4,  4,  4,  4,  8,  9,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,  21,  22},
/* TSINT  */	{0,  1,  2,  3,  4,  3,  4,  3,  8,  9,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,  21,  22},
/* TSUINT */	{0,  1,  2,  4,  4,  4,  4,  4,  8,  9,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,  21,  22},
/* TCHAR  */	{0,  1,  2,  3,  4,  3,  4,  3,  8,  9,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,  21,  22},
/* TFLOAT */	{0,  8,  8,  8,  8,  8,  8,  8,  8,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  8,  20,   8,   8},
/* TIND   */	{0,  9,  9,  9,  9,  9,  9,  9,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   9,   9},
/* TCHAN  */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TARRAY */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TAGGR  */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TUNION */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TFUNC  */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TVOID  */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TADT   */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TPOLY  */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TSCHAR  */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TSFLOAT */	{0,  19,  19,  19,  19,  19,  19,  19,  8,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,  19,  19},
/* TLFLOAT */	{0,  20,  20,  20,  20,  20,  20,  20,  20,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  20,  20,  20,  20},

/* TCLONG */	{ 0,  1,  2, 21, 21, 21, 21, 21,  8,  9,  0,  0,  0,  0,  0,  0,  0,  0,  0, 19, 20, 21, 22},
/* TCULONG */	{ 0,  1,  2, 22, 22, 22, 22, 22,  8,  9,  0,  0,  0,  0,  0,  0,  0,  0,  0, 19, 20, 22, 22},
};

char
logtype[Ntype][Ntype] =
{
/*              X   L  UL   I  UI   S  US   C   F   *  CH  []   A   U F() void ADT PLY SCH SF  LF  CL CUL*/
/* TXXX   */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TLINT  */	{0,  1,  2,  1,  1,  1,  1,  1,  8,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,   1,   1},
/* TLUINT */	{0,  2,  2,  2,  2,  2,  2,  2,  8,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,   2,   2},
/* TINT   */	{0,  1,  2,  3,  4,  3,  4,  3,  8,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,  21,  22},
/* TUINT  */	{0,  1,  2,  4,  4,  4,  4,  4,  8,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,  21,  22},
/* TSINT  */	{0,  1,  2,  3,  4,  3,  4,  3,  8,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,  21,  22},
/* TSUINT */	{0,  1,  2,  4,  4,  4,  4,  4,  8,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,  21,  22},
/* TCHAR  */	{0,  1,  2,  3,  4,  3,  4,  3,  8,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,  21,  22},
/* TFLOAT */	{0,  8,  8,  8,  8,  8,  8,  8,  8,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  8,  20,   8,   8},
/* TIND   */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  9,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TCHAN  */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TARRAY */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TAGGR  */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TUNION */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TFUNC  */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TVOID  */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TADT   */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TPOLY  */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TSCHAR  */	{0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,   0,   0},
/* TSFLOAT */	{0,  19,  19,  19,  19,  19,  19,  19,  8,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  19,  20,  19,  19},
/* TLFLOAT */	{0,  20,  20,  20,  20,  20,  20,  20,  20,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  20,  20,  20,  20},

/* TCLONG */	{ 0,  1,  2, 21, 21, 21, 21, 21,  8,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0, 19, 20, 21, 22},
/* TCULONG */	{ 0,  1,  2, 22, 22, 22, 22, 22,  8,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0, 19, 20, 22, 22},
};

ulong
typeasgn[Ntype] =
{
	0,			/* TXXX */
	MARITH,			/* TLINT */
	MARITH,			/* TLUINT */
	MARITH,			/* TINT */
	MARITH,			/* TUINT */
	MARITH,			/* TSINT */
	MARITH,			/* TSUINT */
	MARITH,			/* TCHAR */
	MARITH,			/* TFLOAT */
	0,			/* TIND */
	0,			/* TCHANNEL */
	0,			/* TARRAY */
	0,			/* TAGGREGATE */
	0,			/* TUNION */
	0,			/* TFUNC */
	0,			/* TVOID */
	0,			/* TADT */
	0,			/* TPOLY */
	MARITH,			/* TSCHAR */
	MARITH,		/* TSFLOAT */
	MARITH,		/* TLFLOAT */
	MARITH,		/* TCLONG */
	MARITH,		/* TCULONG */
};

ulong
convtab[Ntype] =
{
	0,			/* TXXX */
	MARITH|MIND,		/* TLINT */
	MARITH|MIND,		/* TLUINT */
	MARITH|MIND,		/* TINT */
	MARITH|MIND,		/* TUINT */
	MARITH,			/* TSINT */
	MARITH,			/* TSUINT */
	MARITH,			/* TCHAR */
	MARITH,			/* TFLOAT */
	MCONVIND,		/* TIND */
	0,			/* TCHANNEL */
	0,			/* TARRAY */
	0,			/* TAGGREGATE */
	0,			/* TUNION */
	0,			/* TFUNC */
	/*
	 * TVOID: `(void)expr` - discarding a value is always safe
	 * regardless of its type, so every bit is set (not ported from
	 * Plan9-Archive/alef, where this was 0 - native Alef has no such
	 * idiom, e.g. `USED()` covers the same need differently). Added
	 * for C compatibility: this is the extremely common
	 * `(void)unused_param;` used to suppress a compiler's own
	 * unused-parameter warning, hit compiling real C source through
	 * this port for the first time - see the current implementation's "C:
	 * compatibilidade" section.
	 */
	~(ulong)0,		/* TVOID */
	0,			/* TADT */
	0,			/* TPOLY */
	MARITH,			/* TSCHAR */
	MARITH,		/* TSFLOAT */
	MARITH,		/* TLFLOAT */
	MARITH|MIND,		/* TCLONG */
	MARITH|MIND,		/* TCULONG */
};

ulong
typeaddasgn[Ntype] =
{
	0,			/* TXXX */
	MARITH|MIND,		/* TLINT */
	MARITH|MIND,		/* TLUINT */
	MARITH|MIND,		/* TINT */
	MARITH|MIND,		/* TUINT */
	MARITH|MIND,		/* TSINT */
	MARITH|MIND,		/* TSUINT */
	MARITH|MIND,		/* TCHAR */
	MARITH|MIND,		/* TFLOAT */
	MARITH|MIND,		/* TIND */
	0,			/* TCHANNEL */
	0,			/* TARRAY */
	0,			/* TAGGREGATE */
	0,			/* TUNION */
	0,			/* TFUNC */
	0,			/* TVOID */
	0,			/* TADT */
	0,			/* TPOLY */
	MARITH|MIND,		/* TSCHAR */
	MARITH|MIND,		/* TSFLOAT */
	MARITH|MIND,		/* TLFLOAT */
	MARITH|MIND,		/* TCLONG */
	MARITH|MIND,		/* TCULONG */
};

ulong
typeasand[Ntype] =
{
	0,			/* TXXX */
	MARITH,			/* TLINT */
	MARITH,			/* TLUINT */
	MARITH,			/* TINT */
	MARITH,			/* TUINT */
	MARITH,			/* TSINT */
	MARITH,			/* TSUINT */
	MARITH,			/* TCHAR */
	0,			/* TFLOAT */
	0,			/* TIND */
	0,			/* TCHANNEL */
	0,			/* TARRAY */
	0,			/* TAGGREGATE */
	0,			/* TUNION */
	0,			/* TFUNC */
	0,			/* TVOID */
	0,			/* TADT */
	0,			/* TPOLY */
	MARITH,			/* TSCHAR */
	0,		/* TSFLOAT */
	0,		/* TLFLOAT */
	MARITH,		/* TCLONG */
	MARITH,		/* TCULONG */
};
