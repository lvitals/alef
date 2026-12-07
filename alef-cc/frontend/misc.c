/*
 * Ported from Plan9-Archive/alef sys/src/alef/port/misc.c: small
 * tree/type-node helpers, the two Fmt "%N"/"%P" debug-print verbs,
 * and a couple of semantic checks (chkchan, chklval).
 *
 * Port notes:
 *  - Dropped pushlab()/pushjmp()/popjmp() (a stack of Inst* jump
 *    targets) and paramdep()/argexp()/argtree()/depend()/substitute()
 *    (the `become`-statement parameter-clobber analysis, walking that
 *    same Inst stream) together with the four now-unused file-scope
 *    statics (dtest, doff, droot, dlst, dmark) that only served them.
 *    Both were pure support for the native backends' direct
 *    machine-instruction emission (see the prune note in parl.h) -
 *    grep across the original tree confirms neither is called from
 *    anywhere but each architecture's own sugen.c. A C99 backend has
 *    the C compiler do this job instead.
 *  - `sprint(p, "%ld<%R>", ...)`'s `%R` verb (register number) is
 *    registered by the native backend's own output.c
 *    (`fmtinstall('R', Rconv)`), not by anything in this tree; kept
 *    as-is (nodeconv() is a debug/-d dump, not on any normal
 *    compile path), but it will print literally "%R" until a backend
 *    registers that verb.
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "parl.h"
#define Extern extern
#include "globl.h"

void
listcount(Node *n, Node **vec)
{
	Node *p, **work;
	int nw, cap;

	if(n == ZeroN)
		return;
	cap = 64;
	nw = 0;
	work = malloc(cap * sizeof(Node*));
	work[nw++] = n;
	while(nw > 0) {
		p = work[--nw];
		if(p == ZeroN)
			continue;
		if(p->type == OLIST) {
			if(nw + 2 > cap) {
				cap *= 2;
				work = realloc(work, cap * sizeof(Node*));
			}
			work[nw++] = p->right;
			work[nw++] = p->left;
			continue;
		}
		if(vec)
			vec[veccnt] = p;
		veccnt++;
	}
	free(work);
}

int
notunion(Type *t)
{
	for(t = t->next; t; t = t->member) {
		switch(t->type) {
		case TARRAY:
		case TUNION:
			return 0;
		case TADT:
		case TAGGREGATE:
			if(!notunion(t->next))
				return 0;
			break;
		}
	}
	return 1;
}

Node*
dupn(Node *n)
{
	Node *n1;

	n1 = malloc(sizeof(Node));
	*n1 = *n;
	return n1;
}

Node*
an(int type, Node *left, Node *right)
{
	Node *new;

	stats.nodes++;
	new = malloc(sizeof(Node));
	memset(new, 0, sizeof(Node));

	new->left = left;
	new->right = right;
	new->type = type;
	new->srcline = line;
	/* a column only for the line it was taken on (parl.y) */
	new->srccol = srcposline == line ? srcposcol : 0;
	newflag = 1;
	return new;
}

Type*
abt(int type)
{
	Type *new;

	new = malloc(sizeof(Type));
	memset(new, 0, sizeof(Type));
	new->type = type;
	new->nbuf = 0;

	return new;
}

Type*
at(int type, Type *next)
{
	Type *new, *bt;

	stats.types++;

	bt = builtype[type];

	new = malloc(sizeof(Type));
	memset(new, 0, sizeof(Type));
	new->type = type;
	new->next = next;
	new->size = bt->size;
	new->align = bt->align;
	if(next)
		new->class = next->class;
	return new;
}

/*
 * Attach C type qualifiers without mutating shared builtype[] nodes.
 * Returns t unchanged when q is empty or already present.
 */
Type*
withqual(Type *t, int q)
{
	Type *n;

	q &= Qmask;
	if(t == nil || q == 0)
		return t;
	if((t->qual & q) == q)
		return t;
	n = malloc(sizeof(Type));
	*n = *t;
	n->qual = t->qual | q;
	stats.types++;
	return n;
}

/*
 * Apply a leading qualifier (`const char *p`, `(const char *)x`) to the
 * base/pointee, not the outermost pointer.  `char *const p` qualifies the
 * pointer via indsp Tcqual instead.
 *
 * Function types are transparent too: `(const char *(*)(void))` is a
 * pointer to a function returning `const char *`, so const must reach the
 * return type's base — not land on the TFUNC node (that made a later
 * assignment look like it discarded qualifiers).
 */
Type*
qualbase(Type *t, int q)
{
	Type *n;

	q &= Qmask;
	if(t == nil || q == 0)
		return t;
	if(t->type == TIND || t->type == TARRAY) {
		n = at(t->type, qualbase(t->next, q));
		n->qual = t->qual;
		n->size = t->size;
		n->align = t->align;
		n->nelem = t->nelem;
		n->dcltree = t->dcltree;
		return n;
	}
	if(t->type == TFUNC) {
		n = at(TFUNC, qualbase(t->next, q));
		n->proto = t->proto;
		n->size = t->size;
		n->align = t->align;
		return n;
	}
	return withqual(t, q);
}

/*
 * Folds one more `unsigned`/`signed`/`short`/`long` keyword into the
 * combination accumulated so far (parl.y's own left-recursive
 * `numspec`, xtname) - real C's declaration specifiers combine in ANY
 * order and repetition (`short unsigned int` and `unsigned short int`
 * are the exact same type), unlike this grammar's own EARLIER
 * enumeration of only the unsigned/signed-FIRST orderings (18 literal
 * alternatives, one per valid combination - a real, confirmed gap
 * self-hosting this project's own compiler through itself
 * (Makefile.alef): the system cpp's own builtin type macros -
 * `__UINT_LEAST16_TYPE__`, y.tab.c's own generated boilerplate -
 * expand to `short unsigned int`, the reverse order, a hard parse
 * error before this). Diagnoses the same conflicts a real C compiler
 * would (both `unsigned`/`signed`, both `short`/`long`, `long` more
 * than twice) - `add` is always exactly one of NKunsigned/NKsigned/
 * NKshort/NKlong (never more than one bit - parl.y only ever calls
 * this once per keyword actually seen).
 */
int
numkw(int acc, int add)
{
	switch(add) {
	case NKunsigned:
		if(acc & NKsigned)
			diag(nil, "'unsigned' and 'signed' both specified");
		return acc | NKunsigned;
	case NKsigned:
		if(acc & NKunsigned)
			diag(nil, "'unsigned' and 'signed' both specified");
		return acc | NKsigned;
	case NKshort:
		if(acc & (NKlong|NKlonglong))
			diag(nil, "'short' and 'long' both specified");
		if(acc & NKshort)
			diag(nil, "duplicate 'short'");
		return acc | NKshort;
	case NKlong:
		if(acc & NKshort)
			diag(nil, "'short' and 'long' both specified");
		if(acc & NKlonglong)
			diag(nil, "'long' specified too many times");
		if(acc & NKlong)
			return (acc & ~NKlong) | NKlonglong;
		return acc | NKlong;
	}
	fatal("numkw: unknown flag %d", add);
	return acc;
}

/*
 * Resolves the accumulated unsigned/signed/short/long combination
 * (numkw() above) plus an optional trailing `int`/`char` (`isint`/
 * `ischar` - mutually exclusive, both 0 for a bare combination with
 * neither, C's own "int" default) into whichever of Alef's own
 * already-fused integer types (`uint`, `sint`, ...) matches C's
 * promotion rules for it - xtname's own port note has the full
 * mapping table this mirrors exactly, just order-independent now:
 * `unsigned char` is exactly Alef's `byte`/`char` (already unsigned),
 * `long`/`long long` both collapse onto `lint`/`luint` (already >=64
 * bits either way - mpatof.h's own note on Alef's integer width
 * guarantees), `signed char` is the one case where `signed` changes
 * the result (a genuinely signed 8-bit type, unlike plain/`unsigned
 * char` - this port's byte is always unsigned otherwise).
 */
Type*
numspectype(int flags, int isint, int ischar)
{
	int uns, wide, q;

	uns = (flags & NKunsigned) != 0;
	wide = flags & (NKshort|NKlong|NKlonglong);
	q = flags >> NKqshift;

	if(ischar) {
		if(wide)
			diag(nil, "'short'/'long' not allowed with 'char'");
		return withqual(at((flags & NKsigned) ? TSCHAR : TCHAR, 0), q);
	}
	USED(isint);
	if(wide & NKshort)
		return withqual(at(uns ? TSUINT : TSINT, 0), q);
	if(wide) {
		/* C `long` follows the data model (alef-z80: 32 bits); in Alef
		 * source the C spelling stays the language's own lint */
		Type *t = at((wide & NKlonglong) || !cmode ? (uns ? TLUINT : TLINT) : clongkind(uns), 0);

		t->longlong = (wide & NKlonglong) != 0;
		return withqual(t, q);
	}
	return withqual(at(uns ? TUINT : TINT, 0), q);
}

Tinfo*
ati(Type *t, char class)
{
	Tinfo *ti;

	ti = malloc(sizeof(Tinfo));
	memset(ti, 0, sizeof(Tinfo));
	ti->t = t;
	ti->class = class;
	ti->offset = 0;

	return ti;
}

/*
 * Not part of the original misc.c: stknode() was backend-owned (each
 * native backend's own reg.c defined it, declared in that backend's
 * own machdep.h - never in the portable globl.h). It builds an ONAME
 * node for a fresh compiler-introduced temporary of type `o`, which
 * genuinely-frontend code needs too (see tree.c's iter(), which
 * desugars `x := lo to hi` loops into two such temporaries). The
 * original also: (a) assigned the node a real native stack-frame
 * offset (`frame = align(frame, o); frame += o->size; n->ti->offset
 * = -frame;`), and (b) called sucalc(n), the register allocator's
 * Sethi-Ullman complexity estimate. Both are native-codegen concerns
 * with no equivalent need in a C99 backend (Phase 2, not yet
 * started): a temporary there is just a C local variable, which the
 * C compiler lays out and schedules itself. Dropped; ti->offset
 * stays 0 until/unless Phase 2 gives it a new meaning (e.g. an
 * ordinal for name-generation).
 */
Node*
stknode(Type *o)
{
	Node *n;
	char buf[16];

	n = an(ONAME, ZeroN, ZeroN);
	n->sym = malloc(sizeof(Sym));
	memset(n->sym, 0, sizeof(Sym));
	n->ti = ati(o, Automatic);
	n->t = o;

	/* stmp (globl.h) is reset to 0 per-function by decl.c, not
	 * ported yet - kept as the same shared counter, not a local
	 * static, to preserve that. */
	sprint(buf, ".t%lud", stmp++);
	n->sym->name = strdup(buf);

	/*
	 * Native backends read ti->offset as a real [RBP+off] slot.
	 * C99 emit only needs the name. Always grow `frame` so polybox/
	 * polyxerox/typepoly temps don't all land on offset 0 and smash
	 * each other / the first local.
	 */
	if(o != nil && o->size > 0){
		frame = align(frame, o);
		frame += o->size;
		n->ti->offset = -frame;
	}

	return n;
}

/*
 * Not part of the original misc.c: like stknode() above, con() was
 * backend-owned (each native architecture's own reg.c defined an
 * identical copy - unlike stknode() there's no register/stack-offset
 * logic in it at all, just a plain OCONST int node, so it's ported
 * here verbatim rather than adapted).
 */
static int fitsint(vlong, int);

Node*
con(long i)
{
	Node *c;

	c = an(OCONST, ZeroN, ZeroN);
	c->ival = i;

	/*
	 * Real C's own constant-typing rule for a literal that doesn't
	 * fit in a plain `int`: escalate to the narrowest wider type that
	 * CAN represent it (the exact rule for an unsuffixed hex/octal
	 * literal; unsuffixed decimal differs slightly in real C,
	 * escalating to a wider SIGNED type first - but every caller here
	 * carrying a magnitude this large in practice is a hex/octal
	 * bit-pattern constant, and once a value is already at this
	 * backend's own full 64-bit machine width, TLINT vs TLUINT makes
	 * no codegen difference at all - see native.c's OCONV case: only
	 * SUB-64-bit values still need a real widen, sign or zero
	 * depending on this field). This function used to always stamp
	 * `TINT` regardless of magnitude - worse, its OLD `int i`
	 * parameter (this session's own real find, not a guess) ALSO
	 * truncated anything wider through a 32-bit call-time conversion
	 * before this line ever ran, sign-extending back out to 64 bits
	 * the moment the literal's own bit 31 was set - an ordinary hex
	 * bit-pattern constant like `0x80000000` (ltable.c's own real
	 * trigger, unmodified Lua 5.4's `MAXASIZE`, computing `1u << 31`)
	 * silently became a large NEGATIVE 64-bit value instead of the
	 * correct positive one - two compounding real bugs, not one.
	 */
	if(fitsint(i, TINT))
		c->t = builtype[TINT];
	else if(i >= 0 && fitsint(i, TUINT))
		c->t = builtype[TUINT];
	else
		c->t = builtype[TLINT];

	return c;
}

/*
 * C `long`: TCLONG/TCULONG where the data model makes it narrower than
 * `long long` (alef-z80: 32 under 64), else the same TLINT/TLUINT.
 */
int
clongkind(int uns)
{
	if(builtype[TCLONG] != nil && builtype[TCLONG]->size != builtype[TLINT]->size)
		return uns ? TCULONG : TCLONG;
	return uns ? TLUINT : TLINT;
}

/*
 * Whether the 64-bit pattern `i` holds a value of integer type `kind`
 * (its width in this data model): signed i as itself, unsigned i as
 * a non-negative value below 2^bits.
 */
static int
fitsint(vlong i, int kind)
{
	int bits;

	bits = builtype[kind]->size * 8;
	if((1 << kind) & MUNSIGNED)
		return i >= 0 && (bits >= 63 || (uvlong)i < (1ULL << bits));
	if(bits >= 64)
		return 1;
	return i >= -(1LL << (bits - 1)) && i < (1LL << (bits - 1));
}

/* the first of `kinds` that holds the literal's non-negative value */
static Type*
firstfit(vlong i, int *kinds, int n)
{
	int k;

	for(k = 0; k < n; k++)
		if(fitsint(i, kinds[k]))
			return builtype[kinds[k]];
	return builtype[kinds[n - 1]];
}

/*
 * con()'s own real-C-literal-overflow-rule note above admits the
 * simplification it makes (escalate a too-big-for-int unsuffixed
 * literal to TUINT/TLINT purely by whether it fits, ignoring base)
 * assuming every caller in practice hands it a hex/octal bit-pattern
 * constant - true for con()'s other ~70 call sites (all synthetic
 * size/offset/signature values built by this compiler itself, never a
 * literal token), but not for this function's own real trigger: the
 * ONE call site actually reachable from a source-level `Tconst` token
 * (parl.y's `Tconst { $$ = litcon($1, constdecimal); }`), which can
 * just as easily be a plain DECIMAL literal - and real C's rule
 * genuinely differs by base: decimal escalates to a wider SIGNED type
 * only (long, long long), never unsigned; octal/hex tries unsigned int
 * first. Found self-hosting this project's own compiler through
 * itself (Makefile.alef): misc.c's OWN `if(i >= -2147483648LL ...)`
 * above - `-2147483648` unary-minus-desugars (parl.y's `'-' castexpr`
 * rule: `an(OSUB, con(0), $2)`) to `0 - 2147483648`, and the bare
 * literal `2147483648` (one past INT_MAX, decimal) landed on con()'s
 * TUINT bucket - so `-2147483648` itself came out UNSIGNED, and any
 * comparison against it (type.c's condchk()) got silently treated as
 * unsigned instead of signed. `constdecimal` (lex.c, set right before
 * every `Tconst` token) is the one piece of information con() itself
 * never had: which rule applies.
 */
Node*
litcon(long i, int decimal)
{
	Node *c;

	c = con(i);
	/*
	 * C99 6.4.4.1: an integer literal's type is the first that fits in
	 *   no suffix, decimal:      int, long
	 *   no suffix, octal/hex:    int, unsigned int, long, unsigned long
	 *   u:                       unsigned int, unsigned long
	 *   l (long == long long):   long | (octal/hex) long, unsigned long
	 *   ul:                      unsigned long
	 * (`i` arrives as the raw 64-bit pattern, so a set top bit is a value
	 * >= 2^63: only an unsigned long can hold it.) Without this
	 * `0xffffffffffffffffULL` became the int -1, and `-1ULL/2` folded as a
	 * signed division.
	 */
	if(cmode) {
		int kinds[6], n, u, l, ll, lo, ulo;

		/* the lists of C99 6.4.4.1, widths from the data model */
		u = constflags & 1;
		l = constflags & 2;
		ll = constflags & 4;
		lo = clongkind(0);
		ulo = clongkind(1);
		n = 0;
		if(i < 0)		/* >= 2^63: only unsigned long long holds it */
			kinds[n++] = TLUINT;
		else if(u) {
			if(!l)
				kinds[n++] = TUINT;
			if(!ll)
				kinds[n++] = ulo;
			kinds[n++] = TLUINT;
		} else {
			if(!l) {
				kinds[n++] = TINT;
				if(!decimal)
					kinds[n++] = TUINT;
			}
			if(!ll) {
				kinds[n++] = lo;
				if(!decimal)
					kinds[n++] = ulo;
			}
			kinds[n++] = TLINT;
			kinds[n++] = TLUINT;	/* too big for long long: C has no type; keep the bits */
		}
		c->t = firstfit(i, kinds, n);
		constflags = 0;
		return c;
	}
	if(decimal && c->t->type == TUINT)
		c->t = builtype[TLINT];
	return c;
}

void
addarg(Node *n, Node *a)
{
	Node *nf;

	n = n->right;
	while(n->type == OLIST)
		n = n->left;

	nf = an(0, ZeroN, ZeroN);
	*nf = *n;
	n->type = OLIST;
	n->left = a;
	n->right = nf;
	n->t = ZeroT;
}

char not[Nrops] =	/* comrel */
{
	[OEQ] = ONEQ,
	[ONEQ] = OEQ,
	[OLEQ] = OGT,
	[OLOS] = OHI,
	[OLT] = OGEQ,
	[OLO] = OHIS,
	[OGEQ] = OLT,
	[OHIS] = OLO,
	[OGT] = OLEQ,
	[OHI] = OLOS,
};

char inverted[Nrops] =	/* invrel */
{
	[OEQ] = OEQ,
	[ONEQ] = ONEQ,
	[OLEQ] = OGEQ,
	[OLOS] = OHIS,
	[OLT] = OGT,
	[OLO] = OHI,
	[OGEQ] = OLEQ,
	[OHIS] = OLOS,
	[OGT] = OLT,
	[OHI] = OLO,

};

char *treeop[] =
{
	"OADD",
	"OSUB",
	"OMUL",
	"OMOD",
	"ODIV",
	"OIND",
	"OCAST",
	"OADDR",
	"OASGN",
	"OARRAY",
	"OCALL",
	"OCAND",
	"OCASE",
	"OCONST",
	"OCONV",
	"OCOR",
	"ODOT",
	"OELSE",
	"OEQ",
	"OFOR",
	"OFUNC",
	"OGEQ",
	"OGT",
	"OIF",
	"OLAND",
	"OLEQ",
	"OLIST",
	"OLOR",
	"OLSH",
	"OLT",
	"OAGDECL",
	"ONAME",
	"ONEQ",
	"ONOT",
	"OPAR",
	"ORECV",
	"ORET",
	"ORSH",
	"OSEND",
	"OSTORAGE",
	"OSWITCH",
	"OUNDECL",
	"OWHILE",
	"OXOR",
	"OPROTO",
	"OVARARG",
	"ODEFAULT",
	"OCONT",
	"OBREAK",
	"OREGISTER",
	"OINDREG",
	"OARSH",
	"OALSH",
	"OJMP",
	"OLO",
	"OHI",
	"OLOS",
	"OHIS",
	"ODWHILE",
	"OPROCESS",
	"OTASK",
	"OSETDECL",
	"OADDEQ",
	"OSUBEQ",
	"OMULEQ",
	"ODIVEQ",
	"OMODEQ",
	"ORSHEQ",
	"OLSHEQ",
	"OANDEQ",
	"OOREQ",
	"OXOREQ",
	"OTYPE",
	"OGOTO",
	"OLABEL",
	"OPINC",
	"OPDEC",
	"OEINC",
	"OEDEC",
	"OADTDECL",
	"OADTARG",
	"OSELECT",
	"OALLOC",
	"OCSND",
	"OCRCV",
	"OILIST",
	"OINDEX",
	"OUALLOC",
	"OCHECK",
	"ORAISE",
	"ORESCUE",
	"OTCHKED",
	"OBLOCK",
	"OLBLOCK",
	"OBECOME",
	"OITER",
	"OXEROX",
	"OVASGN",
	"OVASTART",
	"OVAARG",
	"OVAEND",
	"OVACOPY",
	"OCOMMA",
	"OCOND",
	"OASM",
	"OASMOP",
	"OBITF",
	"OVLA",
};

/*
 * Latent fragility carried over from the original: if n->type is
 * none of the four cases below (OLIST/OVARARG/ONAME/OPROTO/OADTARG),
 * the switch falls through with `buf` never written, and the
 * strcat(p, buf) below reads that uninitialized stack buffer. Not
 * fixed here (see the "podar ao portar" note at the top of this
 * file: minimal, documented changes) since it's not reachable from
 * anywhere ported so far - decl.c's parameter-list construction
 * (the implementation, not yet ported) is what determines whether a node of any
 * other type can actually appear here. Revisit once decl.c lands. In
 * the meantime this is also why protoconv()'s `if(p != 0)` (p ==
 * strrchr(buf, ',')) has an untested "no comma found at all" branch:
 * every case that *is* covered always appends one.
 */
static void
pargs(Node *n, char *p)
{
	char buf[512];

	if(n == ZeroN)
		return;

	switch(n->type) {
	case OLIST:
		pargs(n->left, p);
		pargs(n->right, p);
		return;

	case OVARARG:
		sprint(buf, "..., ");
		break;

	case ONAME:
	case OPROTO:
	case OADTARG:
		sprint(buf, "%T, ", n->t);
		break;
	}
	strcat(p, buf);
}

int
protoconv(Fmt *f)
{
	Node *n;
	char *p, buf[512];
	int i;

	n = va_arg(f->args, Node *);
	i = sprint(buf, "%T %s(", n->t->next, n->sym->name);
	if(n->left == 0)
		strcat(buf, "void, ");
	else
		pargs(n->left, buf+i);

	p = strrchr(buf, ',');
	if(p != 0) {
		p[0] = ')';
		p[1] = '\0';
	}
	fmtstrcpy(f, buf);
	return 0;
}

int
nodeconv(Fmt *f)
{
	Node *n;
	char *p, buf[256];
	int i;

	n = va_arg(f->args, Node *);

	if(n == 0) {
		strcpy(buf, "ZeroN");
		fmtstrcpy(f, buf);
		return(sizeof(Node*));
	}

	i = sprint(buf, "%s [%d,%d] ", treeop[(uchar)n->type], n->sun, n->islval);
	p = buf+i;

	switch(n->type) {
	default:
		sprint(p, "%T", n->t);
		break;

	case OLABEL:
	case OGOTO:
	case ODOT:
		sprint(p, "%T '%s'", n->t, n->sym->name);
		break;

	case OREGISTER:
		sprint(p, "<%R>", n->reg);
		break;

	case OINDREG:
		sprint(p, "%ld<%R>", n->ival, n->reg);
		break;

	case OCONST:
		switch(n->t->type) {
		default:
			sprint(p, "%T", n->t);
			break;

		case TFLOAT:
		case TSFLOAT:
		case TLFLOAT:
			sprint(p, "%T '%g'", n->t, n->fval);
			break;

		case TLINT:
		case TLUINT:
		case TCLONG:
		case TCULONG:
			sprint(p, "%T '%lld'", n->t, n->ival);
			break;

		case TINT:
		case TUINT:
		case TSINT:
		case TSUINT:
		case TCHAR:
		case TIND:
			sprint(p, "%T '%ld'", n->t, n->ival);
			break;
		}
		break;

	case OFUNC:
	case ONAME:
		if(n->sym == 0)
			sprint(p, ".frame %T", n->t);
		else
			sprint(p, "%T '%s'", n->t, n->sym->name);
		break;
	}
	fmtstrcpy(f, buf);
	return 0 /* (sizeof(Node*)) */;
}

char indent[] = "...........................";

void
ptree(Node *n, int depth)
{
	char *i;

	i = indent+sizeof(indent)-1-depth;
	if(n == ZeroN) {
		print("     %sZ\n", i);
		return;
	}

	if(opt('t') == 1 && n->type == OLIST) {
		ptree(n->left, depth);
		ptree(n->right, depth);
		return;
	}

	depth++;
	print("%-4ld %s%N\n", n->srcline, i, n);
	ptree(n->left, depth);
	ptree(n->right, depth);
}

static
char *chanops[] =
{
	"connect",
	"announce",
	0
};

int
chkchan(Node *n, char *op)
{
	int i;

	for(i = 0; chanops[i] != 0; i++)
		if(strcmp(op, chanops[i]) == 0)
			return 0;

	diag(n, "illegal channel operation: %s", op);
	return 1;
}

int
chklval(Node *n)
{
	if(n->islval)
		return 0;

	diag(n, "not an l-value");
	return 1;
}

/*
 * init(), dynt(), preamble() moved to codegen_c.c: all three were
 * backend-owned pure Inst emission, no type-checking logic to keep
 * here (see codegen_c.c for why they're TODO stubs, not adapted
 * logic, until Phase 2).
 */

/*
 * Not part of the original misc.c: framesize() was backend-owned
 * (8/code.c; the other three architectures' code.c each defined an
 * identical copy) but, unlike init()/dynt()/preamble() above, is
 * pure computation with no Inst emission at all - it just sums
 * (through the `frsize` global) the sizes of a `proc f(args)` call's
 * packed arguments, which typroc() (type2.c) needs to pass as the
 * runtime's ALEF_proc(&f, argsize, args...) byte count. Ported
 * verbatim rather than adapted, for the same reason con() was.
 */
void
framesize(Node *n)
{
	if(n == ZeroN)
		return;

	switch(n->type) {
	case OLIST:
		framesize(n->left);
		framesize(n->right);
		break;

	default:
		frsize = align(frsize, builtype[TINT]);
		frsize += n->t->size;
	}
}

/*
 * A double as the 16 bytes of an x87 extended value (10 significant bytes:
 * the 64-bit mantissa with its explicit integer bit, then sign+15-bit
 * exponent; 6 bytes padding) - a `long double` global initializer. Done by
 * hand so the result does not depend on what `long double` the compiler
 * itself was built with. Denormal doubles are normalized (the extended
 * range holds them as ordinary numbers).
 */
void
dbl2ext(double v, unsigned char *out)
{
	unsigned long bits, mant, m;
	int sign, e, xe, k;

	memcpy(&bits, &v, 8);
	sign = bits >> 63;
	e = (bits >> 52) & 0x7ff;
	mant = bits & 0xfffffffffffffUL;
	memset(out, 0, 16);
	if(e == 0x7ff){
		xe = 0x7fff;
		m = mant ? (0xc000000000000000UL | (mant << 11)) : 0x8000000000000000UL;
	}else if(e == 0){
		if(mant == 0){
			xe = 0;
			m = 0;
		}else{
			k = 0;
			while(!(mant & (1UL << 52))){
				mant <<= 1;
				k++;
			}
			xe = -1022 - k + 16383;
			m = mant << 11;
		}
	}else{
		xe = e - 1023 + 16383;
		m = (1UL << 63) | (mant << 11);
	}
	for(k = 0; k < 8; k++)
		out[k] = m >> (8*k);
	out[8] = xe;
	out[9] = (xe >> 8) | (sign << 7);
}


/*
 * Compound assignment through a pointer, `*E op= r`, must evaluate E
 * once. The Z80 and RISC-V selectors compute the new value by reading
 * `*E` and then re-evaluate E to locate the store, which is only
 * correct when E has no side effect. hoistcompound() runs over a
 * function body before frame collection and rewrites the impure cases
 * to `(tmp = E, *tmp op= r)` with a fresh automatic temporary, so the
 * selectors only ever see a pointer they can evaluate twice.
 */
static int
pureptr(Node *n)
{
	if(n == nil)
		return 1;
	switch(n->type){
	case ONAME: case OCONST:
		return 1;
	case OCONV: case OCAST: case OADDR: case ODOT: case OIND:
	case OADD: case OSUB: case OMUL:
		return pureptr(n->left) && pureptr(n->right);
	}
	return 0;
}

void
hoistcompound(Node *n)
{
	Node *s, *tmp, *as, *cp;

	if(n == nil)
		return;
	hoistcompound(n->left);
	hoistcompound(n->right);
	switch(n->type){
	case OADDEQ: case OSUBEQ: case OMULEQ: case ODIVEQ: case OMODEQ:
	case ORSHEQ: case OLSHEQ: case OANDEQ: case OOREQ: case OXOREQ:
		break;
	default:
		return;
	}
	s = n->left;
	while(s != nil && (s->type == OCONV || s->type == OCAST))
		s = s->left;
	if(s == nil || s->type != OIND || pureptr(s->left))
		return;
	tmp = stknode(s->left->t);
	as = an(OASGN, tmp, s->left);
	as->t = tmp->t;
	s->left = dupn(tmp);
	cp = an(n->type, n->left, n->right);
	*cp = *n;
	n->type = OCOMMA;
	n->left = as;
	n->right = cp;
}

/*
 * lowerconc(): rewrites the concurrency operators the type checker
 * leaves as dedicated nodes into the plain calls libalef expects, so a
 * native back-end only ever sees ordinary calls.
 *
 *   <-c                 ORECV(ALEF_rcvT, c)   ->  ALEF_rcvT(c, typesig(T))
 *   proc f(a, b)        ALEF_proc(&f, size, a, b)
 *                       ->  ALEF_proc(&thunk, (p = malloc(n), p[0] = a,
 *                                              p[1] = b, p))
 *
 * (`task` is the same with ALEF_task.) Runs before frame collection.
 */
static void
flatlist(Node *n, Node **out, int *nout, int max)
{
	if(n == nil)
		return;
	if(n->type == OLIST) {
		flatlist(n->left, out, nout, max);
		flatlist(n->right, out, nout, max);
		return;
	}
	if(*nout >= max)
		fatal("proc/task call has too many arguments");
	out[(*nout)++] = n;
}

/* A frame temporary — stknode() now assigns the native slot. */
static Node*
nativetemp(Type *t)
{
	return stknode(t);
}

/* Eight-byte slots an argument occupies in the proc/task block. */
static int
argslots(Type *t)
{
	if(t == nil)
		return 1;
	if(t->type == TAGGREGATE || t->type == TUNION || t->type == TADT){
		if(t->size <= 0)
			fatal("native backend: proc/task aggregate of unknown size");
		return (int)((t->size + 7) / 8);
	}
	if(t->type == TLFLOAT)
		return 2;
	return 1;
}

static void
lowerproc(Node *n)
{
	Node *args[Maxthunkargs + 2], *tmp, *seq, *store, *dst, *val, *fnaddr;
	Type *lintp, *voidp, *at_;
	Thunk *th;
	char buf[64];
	static int nthunk;
	int i, nargs, nreal, slot, ns;

	nargs = 0;
	flatlist(n->right, args, &nargs, Maxthunkargs + 2);
	if(nargs < 2)
		return;
	if(args[0]->type != OADDR || args[0]->left == nil || args[0]->left->type != ONAME)
		fatal("native backend: proc/task through a function pointer is not supported yet");
	nreal = nargs - 2;

	lintp = at(TIND, builtype[TLINT]);
	voidp = at(TIND, builtype[TVOID]);
	th = malloc(sizeof(*th));
	memset(th, 0, sizeof(*th));
	th->fn = args[0]->left->sym;
	th->fnt = args[0]->left->t;
	th->nargs = nreal;
	snprint(buf, sizeof buf, "__alef_thunk%d", nthunk++);
	th->sym = lookup(buf);
	if(th->sym == nil)
		th->sym = enter(buf, 0);
	th->next = pendingthunks;
	pendingthunks = th;

	slot = 0;
	for(i = 0; i < nreal; i++) {
		at_ = args[i+2]->t;
		if(at_ == nil || at_->type == TARRAY)
			fatal("native backend: proc/task argument of type %T is not supported yet", at_);
		ns = argslots(at_);
		if(slot + ns > 64)
			fatal("native backend: proc/task argument block too large");
		th->t[i] = at_;
		th->slot0[i] = slot;
		slot += ns;
	}
	th->nslots = slot > 0 ? slot : 1;

	tmp = nativetemp(lintp);
	val = an(OCALL, dupn(allocnode), con(8L * th->nslots));
	val->t = voidp;
	val = an(OCONV, val, nil);
	val->t = lintp;
	seq = an(OASGN, dupn(tmp), val);
	seq->t = lintp;
	for(i = 0; i < nreal; i++) {
		at_ = th->t[i];
		dst = an(OADD, dupn(tmp), con(8L * th->slot0[i]));
		dst->t = lintp;
		if(at_->type == TFLOAT || at_->type == TSFLOAT || at_->type == TLFLOAT) {
			dst = an(OCONV, dst, nil);
			dst->t = at(TIND, at_);
			dst = an(OIND, dst, nil);
			dst->t = at_;
			val = args[i+2];
		} else if(at_->type == TAGGREGATE || at_->type == TUNION || at_->type == TADT) {
			/* Store the whole aggregate at the first slot; it may
			 * span several consecutive eight-byte slots. */
			dst = an(OCONV, dst, nil);
			dst->t = at(TIND, at_);
			dst = an(OIND, dst, nil);
			dst->t = at_;
			val = args[i+2];
		} else {
			dst = an(OIND, dst, nil);
			dst->t = builtype[TLINT];
			val = an(OCONV, args[i+2], nil);
			val->t = builtype[TLINT];
		}
		store = an(OASGN, dst, val);
		store->t = dst->t;
		seq = an(OCOMMA, seq, store);
		seq->t = store->t;
	}
	seq = an(OCOMMA, seq, dupn(tmp));
	seq->t = lintp;

	fnaddr = dupn(args[0]);
	fnaddr->left = dupn(args[0]->left);
	fnaddr->left->sym = th->sym;
	n->right = an(OLIST, fnaddr, seq);
}


/*
 * `alt { case ...: }` -> fill an AlefAltCase[] (alefrt.h) on the stack,
 * `sel = ALEF_doselect(cases, n)`, then `switch(sel)` over the original
 * case bodies (each followed by a break).
 */
enum { Altcase = 40 };	/* sizeof(AlefAltCase) on LP64 */

static Node*
altstore(Node *base, long off, Type *t, Node *val)
{
	Node *dst, *st;

	dst = an(OADD, dupn(base), con(off));
	dst->t = at(TIND, builtype[TLINT]);
	dst = an(OCONV, dst, nil);
	dst->t = at(TIND, t);
	dst = an(OIND, dst, nil);
	dst->t = t;
	st = an(OASGN, dst, val);
	st->t = t;
	return st;
}

static Node*
altword(Node *v)
{
	Node *c;

	c = an(OCONV, v, nil);
	c->t = builtype[TLINT];
	return c;
}

static void
altcases(Node *cases, Node *base, Node *sel, Node **setup, int *idx)
{
	Node *cond, *chn, *dst, *val, *sv, *addr, *st, *brk, *fc, *signature;
	Node *casearr[64], *condarr[64];
	long off;
	int issend, size, ncase, i;
	int hasbrk;

	(void)sel;
	ncase = 0;
	/* Flatten into an array so fall-through can see the next case. */
	{
		Node *stack[64];
		int sp;

		sp = 0;
		if(cases != nil)
			stack[sp++] = cases;
		while(sp > 0){
			Node *c = stack[--sp];
			if(c->type == OLIST){
				if(c->right != nil)
					stack[sp++] = c->right;
				if(c->left != nil)
					stack[sp++] = c->left;
				continue;
			}
			if(c->type != OCASE)
				fatal("native backend: alt supports channel-operation cases only");
			if(ncase >= 64)
				fatal("native backend: alt has too many cases");
			casearr[ncase] = c;
			condarr[ncase] = c->left;
			ncase++;
		}
	}

	for(i = 0; i < ncase; i++){
		cases = casearr[i];
		cond = condarr[i];
		dst = nil;
		if(cond->type == OASGN) {
			dst = cond->left;
			cond = cond->right;
		}
		val = nil;
		if(cond->type == ORECV) {
			issend = 0;
			chn = cond->right->type == OLIST ? cond->right->left : cond->right;
			size = cond->t->size;	/* the variant this case picked */
			signature = con(typesig(cond->t));
		} else if(cond->type == OCALL) {
			Node *a[4];
			int na;

			issend = 1;
			na = 0;
			flatlist(cond->right, a, &na, 4);
			if(na < 2)
				fatal("native backend: malformed alt send case");
			chn = a[0];
			val = a[1];
			size = val->t->size;
			signature = na >= 3 ? a[2] : con(typesig(val->t));
		} else
			fatal("native backend: alt case is not a channel operation");

		off = Altcase * (long)i;
		st = altstore(base, off, builtype[TLINT], altword(chn));
		*setup = an(OLIST, *setup, st);
		*setup = an(OLIST, *setup, altstore(base, off+8, builtype[TINT], con(issend)));
		if(issend) {
			sv = nativetemp(val->t);
			st = an(OASGN, sv, val);
			st->t = val->t;
			*setup = an(OLIST, *setup, st);
			addr = an(OADDR, dupn(sv), nil);
			addr->t = at(TIND, val->t);
			*setup = an(OLIST, *setup, altstore(base, off+16, builtype[TLINT], altword(addr)));
			*setup = an(OLIST, *setup, altstore(base, off+24, builtype[TLINT], altword(con(0))));
		} else {
			*setup = an(OLIST, *setup, altstore(base, off+16, builtype[TLINT], altword(con(0))));
			if(dst != nil && dst->type == OILIST) {
				/* `case (a, b) = <-c:` - receive into a temp,
				 * destructure it first thing in the case body */
				sv = nativetemp(chn->t->next);
				st = an(OASGN, dst, dupn(sv));
				st->t = sv->t;
				cases->right = an(OLIST, st, cases->right);
				addr = an(OADDR, dupn(sv), nil);
				addr->t = at(TIND, sv->t);
				val = altword(addr);
			} else if(dst != nil) {
				addr = an(OADDR, dst, nil);
				addr->t = at(TIND, dst->t);
				val = altword(addr);
			} else
				val = altword(con(0));
			*setup = an(OLIST, *setup, altstore(base, off+24, builtype[TLINT], val));
		}
		*setup = an(OLIST, *setup, altstore(base, off+32, builtype[TINT], con(size)));
		*setup = an(OLIST, *setup, altstore(base, off+36, builtype[TINT], signature));

		/* Detect a trailing break in the case body (manual: without
		 * break, fall through and force the next case's communication). */
		hasbrk = 0;
		{
			Node *b = cases->right;
			while(b != nil && b->type == OLIST && b->right != nil)
				b = b->right;
			if(b != nil && b->type == OLIST)
				b = b->left;
			if(b != nil && b->type == OBREAK)
				hasbrk = 1;
		}
		cases->left = con(i);
		if(hasbrk){
			/* keep the user's break; nothing to add */
		}else if(i + 1 < ncase){
			/* Force the next communication, then fall into its body. */
			fc = dupn(condarr[i + 1]);
			cases->right = an(OLIST, cases->right, fc);
		}else{
			brk = an(OBREAK, nil, nil);
			brk->ival = 1;
			cases->right = an(OLIST, cases->right, brk);
		}
	}
	*idx = ncase;
}

static int
altcount(Node *cases)
{
	if(cases == nil)
		return 0;
	if(cases->type == OLIST)
		return altcount(cases->left) + altcount(cases->right);
	return cases->type == OCASE;
}

static void
lowerselect(Node *n)
{
	Node *arr, *base, *sel, *setup, *call, *cases;
	Type *at_;
	int ncase, idx;

	cases = n->left;
	ncase = altcount(cases);
	at_ = at(TARRAY, builtype[TLINT]);
	at_->size = Altcase * (ncase > 0 ? ncase : 1);
	at_->nelem = at_->size / 8;
	arr = nativetemp(at_);
	base = an(OADDR, arr, nil);
	base->t = at(TIND, builtype[TLINT]);
	sel = nativetemp(builtype[TINT]);

	setup = an(OCONST, nil, nil);	/* harmless first statement: the chain needs a seed */
	setup->ival = 0;
	setup->t = builtype[TINT];
	idx = 0;
	altcases(cases, base, sel, &setup, &idx);

	call = an(OCALL, dupn(doselect), an(OLIST, dupn(base), con(ncase)));
	call->t = builtype[TINT];
	call = an(OASGN, dupn(sel), call);
	call->t = builtype[TINT];
	n->type = OLIST;
	n->left = an(OLIST, setup, call);
	n->right = an(OSWITCH, dupn(sel), cases);
	n->t = nil;
}

/*
 * `par { s1; s2; … }` → build an array of arm functions and call
 * ALEF_par(fns, n, frame). Each arm is emitted later as
 * `void arm(void *frame)` with RBP = frame so automatics are shared.
 */
static void
lowerpar(Node *n)
{
	Node *blk, *stmts[32], *fns, *base, *store, *seq, *call, *fp, *addr;
	Node *one;
	Type *fntp, *arrt, *voidp;
	ParArm *arm;
	char buf[64];
	static int npar;
	int i, ns, site;

	blk = n->left;
	if(blk == nil)
		return;
	/* Unwrap a single OBLOCK so we see the statement list. */
	if(blk->type == OBLOCK || blk->type == OLBLOCK)
		blk = blk->left;
	ns = 0;
	flatlist(blk, stmts, &ns, 32);
	if(ns <= 0){
		n->type = OLIST;
		n->left = n->right = nil;
		return;
	}
	if(parnode == nil)
		fatal("native backend: ALEF_par not bound");

	voidp = at(TIND, builtype[TVOID]);
	fntp = at(TIND, at(TFUNC, builtype[TVOID]));
	arrt = at(TARRAY, fntp);
	arrt->size = builtype[TIND]->size * ns;	/* the runtime indexes fns[i] */
	arrt->nelem = ns;
	fns = nativetemp(arrt);
	base = an(OADDR, fns, nil);
	base->t = at(TIND, fntp);

	/* taken before lowering the arms: a par nested in one gets its own */
	site = npar++;
	seq = nil;
	for(i = 0; i < ns; i++){
		Type *funt;

		arm = malloc(sizeof(*arm));
		memset(arm, 0, sizeof(*arm));
		snprint(buf, sizeof buf, "__alef_par%d_%d", site, i);
		arm->sym = lookup(buf);
		if(arm->sym == nil)
			arm->sym = enter(buf, 0);
		arm->body = stmts[i];
		lowerconc(arm->body);
		arm->next = pendingpararms;
		pendingpararms = arm;

		funt = at(TFUNC, builtype[TVOID]);
		one = an(ONAME, nil, nil);
		one->sym = arm->sym;
		one->t = funt;
		addr = an(OADDR, one, nil);
		addr->t = fntp;
		store = an(OADD, dupn(base), con((long)builtype[TIND]->size * i));
		store->t = at(TIND, builtype[TLINT]);
		store = an(OCONV, store, nil);
		store->t = at(TIND, fntp);
		store = an(OIND, store, nil);
		store->t = fntp;
		store = an(OASGN, store, addr);
		store->t = fntp;
		seq = seq == nil ? store : an(OLIST, seq, store);
	}

	/* Frame pointer: special ONAME "__alef_frame" → RBP in the back-end. */
	fp = an(ONAME, nil, nil);
	fp->sym = enter("__alef_frame", 0);
	fp->t = voidp;
	fp->ti = malloc(sizeof(*fp->ti));
	memset(fp->ti, 0, sizeof(*fp->ti));
	fp->ti->class = External;	/* not a stack slot */

	call = an(OCALL, dupn(parnode), an(OLIST, dupn(base), an(OLIST, con(ns), fp)));
	call->t = builtype[TVOID];
	n->type = OLIST;
	n->left = seq;
	n->right = call;
	n->t = nil;
}

/*
 * `&__alef_guardN`: a fresh, zeroed, file-local AlefGuard (alefrt.h:
 * an int then a 40-byte AlefLock, 48 bytes, 8-aligned) for one guarded
 * site. Being this unit's own static, a site never shares its lock
 * with another unit's, and there is no limit on how many there are.
 */
Node *guardsites;	/* the sites made since the last function emitted */

Node*
guardsite(void)
{
	static int nguard;
	char buf[32];
	Node *g, *a;
	Type *t;

	t = at(TARRAY, builtype[TLINT]);
	t->size = 48;
	t->class = Internal;
	snprint(buf, sizeof buf, "__alef_guard%d", nguard++);
	g = an(ONAME, nil, nil);
	g->sym = enter(buf, 0);
	g->t = t;
	g->ti = ati(t, Internal);
	guardsites = guardsites == nil ? g : an(OLIST, guardsites, g);
	a = an(OADDR, g, nil);
	a->t = at(TIND, builtype[TVOID]);
	return a;
}

static void
lowerguard(Node *n)
{
	Node *enter, *leave, *body, *site;

	if(guardenternode == nil || guardleavenode == nil)
		fatal("native backend: ALEF_guardenter/leave not bound");
	body = n->left;
	site = guardsite();
	enter = an(OCALL, dupn(guardenternode), site);
	enter->t = builtype[TVOID];
	leave = an(OCALL, dupn(guardleavenode), dupn(site));
	leave->t = builtype[TVOID];
	n->type = OLIST;
	n->left = an(OLIST, enter, body);
	n->right = leave;
	n->t = nil;
}

void
lowerconc(Node *n)
{
	if(n == nil)
		return;
	if(n->type == OSELECT)
		lowerselect(n);
	else if(n->type == OPAR)
		lowerpar(n);
	else if(n->type == OLBLOCK)
		lowerguard(n);
	lowerconc(n->left);
	lowerconc(n->right);
	switch(n->type) {
	case ORECV:
		if(n->t != nil && (n->t->type == TAGGREGATE || n->t->type == TUNION ||
		   n->t->type == TADT)) {
			/* complex value: ALEF_rcvmem(chan, &tmp, size, typesig), then tmp */
			Node *tmp, *call, *ch, *sz;

			ch = n->right->left;
			sz = n->right->right;
			tmp = nativetemp(n->t);
			call = an(OADDR, dupn(tmp), nil);
			call->t = at(TIND, n->t);
			call = an(OCALL, n->left, an(OLIST, ch, an(OLIST, call,
				an(OLIST, sz, con(typesig(n->t))))));
			call->t = at(TIND, builtype[TVOID]);
			n->type = OCOMMA;
			n->left = call;
			n->right = dupn(tmp);
			break;
		}
		n->type = OCALL;
		n->right = an(OLIST, n->right, con(typesig(n->t)));
		/* a pointer or channel travels as ALEF_rcvlint's long long:
		 * where it is narrower (alef-z80) the call is typed long long
		 * and converted, so the result is read from where the runtime
		 * returns it */
		if((n->t->type == TIND || n->t->type == TCHANNEL) &&
		   n->t->size != builtype[TLINT]->size) {
			Node *call;

			call = an(OCALL, n->left, n->right);
			call->t = builtype[TLINT];
			n->type = OCONV;
			n->left = call;
			n->right = nil;
		}
		break;
	case OCALL:
		if(n->left != nil && n->left->type == ONAME && n->left->sym != nil &&
		   (strcmp(n->left->sym->name, "ALEF_proc") == 0 ||
		    strcmp(n->left->sym->name, "ALEF_task") == 0))
			lowerproc(n);
		break;
	}
}

/*
 * Targets without the concurrency runtime capability have no libalef.
 * Refuse Alef concurrency constructs with a compile-time error at the
 * construct's own line instead of an undefined-symbol link. Returns 1
 * when something was refused (only the first construct is reported).
 */
int
refuseconc(const char *target, Node *n)
{
	char *what, *name;

	if(n == nil)
		return 0;
	if(refuseconc(target, n->left) || refuseconc(target, n->right))
		return 1;
	what = nil;
	switch(n->type) {
	case OPAR:
		what = "'par'";
		break;
	case OSELECT:
		what = "'alt'";
		break;
	case ORECV:
		what = "a channel receive";
		break;
	case OLBLOCK:
		what = "a guarded block";
		break;
	case OCALL:
		if(n->left != nil && n->left->type == ONAME && n->left->sym != nil){
			name = n->left->sym->name;
			if(strncmp(name, "ALEF_", 5) == 0)
				what = "this process, task or channel operation";
		}
		break;
	}
	if(what == nil)
		return 0;
	diag(n, "%s needs the Alef concurrency runtime, which target %s does not have",
		what, target);
	return 1;
}
