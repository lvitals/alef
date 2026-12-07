/*
 * Ported from Plan9-Archive/alef sys/src/alef/port/decl.c: symbol-
 * table scoping (enterblock/leaveblock/pushdcl/pushi/atinfo),
 * function/type declaration processing (fundecl/funproto/newtype/
 * adtfunc/adtchk), and prototype comparison (argcmp/protocmp).
 *
 * Port notes:
 *  - pbt() dropped: it only ever ran behind `if(acid) pbt(s, t);`
 *    (see atinfo() below), formatting symbol/type info into the
 *    Biobuf `ao` in the Acid debugger's own declaration syntax. Acid
 *    support isn't a goal of this port (nothing to debug through it
 *    once the backend targets C99 - gdb/lldb work directly on that;
 *    see the "fica de fora" list). Its one call site is now a no-op.
 *  - preamble() (fundecl()'s last statement) was backend-owned (each
 *    native architecture's own inst.c defined a copy): pure Inst
 *    emission of the function-entry pseudo-instruction, plus setting
 *    funentry/becomentry (bookkeeping this port already dropped -
 *    see the note in globl.h). Added to misc.c as a TODO no-op
 *    alongside init()/dynt(), for the same reason.
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include <ctype.h>
#define Extern extern
#include "parl.h"
#include "globl.h"
#include "y.tab.h"

char *sclass[] =
{
	"????",
	"internal",
	"external",
	"global",
	"parameter",
	"automatic",
	"argument",
	"private"
};

static Type *autotype;	/* `__auto_type` placeholder (autotypemark()) */

void
c_symtab_init(void)
{
	if(csymtab)
		symtab_free(csymtab);
	csymtab = symtab_new();
	paramscope = 0;
}

void
c_symtab_fini(void)
{
	if(csymtab){
		symtab_free(csymtab);
		csymtab = 0;
	}
	paramscope = 0;
}

/*
 * A block-scope typedef may reuse the name of an outer typedef
 * (`typedef int T; f(){ typedef char T; }`). The Sym carries a single
 * ltype/lexval, so the outer meaning is saved here and put back by
 * leaveblock() when the declaring scope closes.
 */
typedef struct Tdshadow Tdshadow;
struct Tdshadow
{
	Sym*		sym;
	Type*		ltype;
	int		lexval;
	int		scope;
	Tdshadow*	next;
};
static Tdshadow *tdshadows;

/* 1 if a typedef of `s` here hides an outer one instead of redeclaring it. */
static int
typedefhides(Sym *s)
{
	Tdshadow *d;

	if(!cmode || csymtab == 0 || Scope <= 0 || s->ltype == nil)
		return 0;
	if(symtab_lookup_here(csymtab, s->name, NsOrdinary) != 0)
		return 0;
	d = malloc(sizeof(*d));
	d->sym = s;
	d->ltype = s->ltype;
	d->lexval = s->lexval;
	d->scope = Scope;
	d->next = tdshadows;
	tdshadows = d;
	s->ltype = nil;
	return 1;
}

static void
typedefrestore(void)
{
	Tdshadow *d;

	while(tdshadows != nil && tdshadows->scope >= Scope) {
		d = tdshadows;
		tdshadows = d->next;
		d->sym->ltype = d->ltype;
		d->sym->lexval = d->lexval;
		free(d);
	}
}

void
c_bind_typedef(Sym *s, Type *t)
{
	if(csymtab == 0 || s == 0)
		return;
	symtab_insert(csymtab, s->name, NsOrdinary, BkTypedef, t);
}

void
c_bind_object(Sym *s, Tinfo *ti)
{
	if(csymtab == 0 || s == 0)
		return;
	symtab_insert(csymtab, s->name, NsOrdinary, BkObject, ti);
}

/*
 * Bind a just-parsed C parameter so a later parameter's array dimension
 * can name it (`int a[n]`). Opens one csymtab scope for the whole
 * parameter list; fundecl's enterblock() adopts that scope.
 */
void
c_param_bind(Node *n)
{
	Tinfo *ti;

	if(!cmode || csymtab == 0 || n == 0 || n->sym == 0 || n->t == 0)
		return;
	if(n->type == OVARARG || n->type == OPROTO)
		return;

	if(!paramscope){
		symtab_enter_scope(csymtab);
		paramscope = 1;
	}

	ti = malloc(sizeof(Tinfo));
	memset(ti, 0, sizeof(*ti));
	ti->t = n->t;
	ti->class = Parameter;
	ti->block = Scope;
	ti->istemp = 1;
	ti->s = n->sym;
	ti->next = n->sym->instance;
	n->sym->instance = ti;
	n->ti = ti;
	symtab_insert(csymtab, n->sym->name, NsOrdinary, BkObject, ti);
}

/*
 * Prototype-only declarator: drop the parameter csymtab scope and the
 * temporary instance bindings. Definitions hand the scope to enterblock().
 */
void
c_param_proto_done(void)
{
	Symbind *b;
	Tinfo *ti;

	if(!cmode || csymtab == 0 || !paramscope)
		return;

	for(b = csymtab->scopes[csymtab->depth]; b; b = b->scopenext){
		if(b->kind != BkObject || b->decl == 0)
			continue;
		ti = b->decl;
		if(ti->istemp && ti->s && ti->s->instance == ti)
			ti->s->instance = ti->next;
	}
	symtab_leave_scope(csymtab);
	paramscope = 0;
}

void
enterblock(void)
{
	Scope++;
	if(Scope >= Sdepth)
		fatal("enterblock too deep");

	block[Scope] = 0;
	blocktail[Scope] = 0;
	if(cmode && csymtab){
		if(paramscope){
			/* Parameter list already opened this csymtab scope. */
			paramscope = 0;
		}else
			symtab_enter_scope(csymtab);
	}
}

/*
 * The list of locals THIS block declared, as an OLIST chain of plain
 * ONAME leaves (`->sym`/`->t` only) - cemit.c's own clocals() shape,
 * previously built directly from `autolist`'s own raw declarator
 * list (parl.y's block rule). Real C99's mixed declarations-and-code
 * (this session's own fix - a declaration is now just another kind
 * of `nlstmnt`, interleaved into `slist` wherever it appears, each
 * one's `pushdcl()` already appending its own Tinfo onto `block[Scope]`
 * the moment it's parsed) means there's no longer a single up-front
 * declarator list to hand back - `block[Scope]`'s own Tinfo chain
 * (`pushi()`'s own append-to-tail order, so already in declaration
 * order) is the new, single source of truth for both this list and
 * `scopeis()`'s own stack-offset pass just above it - call this
 * BEFORE `leaveblock()` runs (it doesn't free anything, just walks
 * the chain and decrements `Scope`, but Scope needs to still be THIS
 * block's own for `block[Scope]` to mean anything here).
 */
Node*
scopelocals(void)
{
	Tinfo *t;
	Node *n, *chain;

	chain = nil;
	for(t = block[Scope]; t; t = t->dcllist) {
		if(t->s == 0)
			continue;
		n = an(ONAME, nil, nil);
		n->sym = t->s;
		n->t = t->t;
		n->ti = t;
		n->init = t->init;
		chain = chain == nil ? n : an(OLIST, chain, n);
	}
	return chain;
}

void
leaveblock(void)
{
	Tinfo *t;

	for(t = block[Scope]; t; t = t->dcllist) {
		if(t->s == 0)
			continue;
		if(opt('s'))
			print("p<%d> %s %T %s offset %ld\n",
			Scope, sclass[t->class], t->t, t->s->name, t->offset); 

		if(t->ref == 0)
			warn(0, "%s %T %s declared but not used",
			sclass[t->class], t->t, t->s->name);

		t->s->instance = t->next;
	}

	if(cmode && csymtab)
		symtab_leave_scope(csymtab);
	typedefrestore();

	Scope--;
	if(Scope < 0)
		fatal("leaveblock: Scope < 0");
}

/*
 * Append `new` to this scope's own declaration chain. `blocktail`
 * (globl.h's own note) is why this is a constant-time append rather than
 * a walk to the end of a chain that, at file scope in a real
 * amalgamation, is tens of thousands of entries long.
 */
static void
pushi(Tinfo *new)
{
	/* Already the last entry: appending would link it to itself and
	 * spin every later walk of this chain forever. The one caller that
	 * can reach here twice for the same Tinfo is atinfo()'s own istemp
	 * reuse (see its note) - which pushes a Tinfo this chain has never
	 * held - but the old walk-to-the-end form had the identical hazard
	 * and paid for it once already, so it stays guarded. */
	if(blocktail[Scope] == new)
		return;
	new->dcllist = 0;
	if(block[Scope] == 0)
		block[Scope] = new;
	else
		blocktail[Scope]->dcllist = new;
	blocktail[Scope] = new;
}

/*
 * First non-temporary instance on `s`. `c_param_bind()` may push
 * `istemp` Parameter entries onto a Sym while that parameter list is
 * still being parsed (so a later dimension can name an earlier
 * parameter). Those are not prior declarations of the name itself -
 * real C keeps the function name and its parameters in separate
 * scopes - so redeclaration checks must walk past them.
 */
static Tinfo*
solidinstance(Sym *s)
{
	Tinfo *ti;

	for(ti = s->instance; ti != nil && ti->istemp; ti = ti->next)
		;
	return ti;
}

/*
 * Allocate a typeinfo and install an instance of the variable
 * at the current scope
 */
Tinfo*
atinfo(Node *n, Type *t)
{
	int ok;
	Sym *s;
	Tinfo *new, *i;

	s = n->sym;
	new = malloc(sizeof(Tinfo));
	/* Every field starts zeroed: `asmreg` (read by the amd64 register
	 * allocator and IR lowering) was left uninitialized the same way as
	 * `istemp` below; zeroing the object fixes the whole class. */
	memset(new, 0, sizeof(*new));
	/*
	 * `new->istemp` was never initialized here - garbage from
	 * malloc(), not necessarily 0. Real bug, found via a genuine
	 * infinite loop in pushi() (`for(l = block[Scope]; l->dcllist;
	 * l = l->dcllist);` spinning forever), root-caused with gdb:
	 * whichever malloc() call happened to land this Tinfo on freed
	 * memory with a stray nonzero byte at istemp's own offset made
	 * the VERY NEXT atinfo() call for the SAME symbol (every
	 * top-level function prototype reaches atinfo() twice - see
	 * funproto()'s own call, on top of this one) wrongly take the
	 * "istemp placeholder, reuse and re-push" branch just below
	 * (`i != nil && i->block == Scope && i->istemp`) on an object
	 * that was never a real istemp placeholder and had ALREADY been
	 * pushi()'d once - pushi()'s own `new->dcllist = 0` then
	 * `l->dcllist = new` handed back the very same object, so the
	 * list ends up pointing at itself. Reproduced with a minimal
	 * file of N trivial `extern int f(int);` prototypes and nothing
	 * else - purely a matter of malloc() eventually recycling a
	 * chunk with a stray nonzero byte there (166 of them on this
	 * build/allocator - the exact count is incidental, not a real
	 * threshold), no special identifier or construct involved.
	 * pushdcl()'s own OPROTO case (this same file) and parl.y's own
	 * istemp-placeholder mid-rule action already memset() a fresh
	 * Tinfo for exactly this reason - this call site is the one
	 * that had been missed.
	 */
	new->istemp = 0;
	new->block = Scope;
	new->t = t;
	new->init = n->init;
	new->s = s;
	new->offset = 0;
	new->class = t->class;
	new->ref = 0;
	n->ti = new;

	/*
	 * Real C's combined local declare+init (`int x = 5;` inside a
	 * function) used to be an outright diag() here ("automatic
	 * initialisation is illegal") - a genuine Alef-native language
	 * restriction (verbatim from the original Plan9 compiler, not a
	 * porting bug), but incompatible with the "Alef is a strict
	 * superset of C" goal this port also has: virtually every real C
	 * function relies on it. Lifted rather than hacked around - the
	 * grammar already fully supported the `= zelist` syntax here
	 * (ivardecl's zinit, used identically by both automatics and
	 * globals), only this semantic check ever rejected it, and
	 * nothing downstream needs to special-case Scope for it - see
	 * parl.y's block/Tguard actions and their new localinit() call
	 * (decl.c), which resugars the combined form back into a plain
	 * declaration plus an ordinary `name = expr;` assignment
	 * statement (Alef's own, already fully supported) spliced into
	 * the block right where the C source itself puts it.
	 */

	if(t->class == Private) {
		if(n->init)
			diag(n, "private initialisation is illegal");

		/*
		 * `private`: one copy per proc. The original kept it in a
		 * machine register it reserved per process (privreg); neither
		 * backend here reserves one, and a proc is a thread, so a file-
		 * scope private is a thread-local global, and one inside a
		 * function - on its thread's own stack already - an automatic.
		 */
		t = tmcpy(t);
		if(Scope == 0) {
			t->class = Global;
			t->tls = 1;
		} else
			t->class = Automatic;
		new->t = t;
		new->class = t->class;
		n->t = t;
	}

	i = s->instance;
	/* was: if(acid) pbt(s, t); - see the port note at the top of
	 * this file. */

	/*
	 * `i->istemp` - a TEMPORARY registration ivardecl's own mid-rule
	 * action (parl.y) pushed onto `s->instance` while parsing this
	 * SAME vardecllist (globl.h's own `curdecltype` note has the full
	 * ABI-unrelated story: letting a declarator's own initializer see
	 * itself, `Type *var = calloc(1, sizeof *var);`, or an EARLIER
	 * sibling in the same comma-list, `char special[] = "...", *s =
	 * special;` - vix/'s own real, unmodified trigger, vix-cmds.c).
	 * Never a genuine conflict with the REAL registration reaching
	 * here for the identical Sym - but simply discarding it (an
	 * earlier version of this fix did exactly that, orphaning it and
	 * registering a completely separate `new` Tinfo in its place) is
	 * WRONG, not just wasteful: every reference already parsed
	 * against the temporary one (that earlier sibling's own `special`
	 * read, above) holds a Node `->ti` pointing AT IT specifically -
	 * a fresh, separate `new` would leave `i`'s own `->offset` frozen
	 * at its placeholder 0 forever, so `s` ended up reading from the
	 * wrong stack slot at runtime even though everything typechecked
	 * fine (confirmed the hard way: `*s` came back 192, not 'a' - `s`
	 * and `special`'s own real addresses differed by exactly the
	 * frame's own alignment slop). REUSING `i` instead - updating it
	 * in place with the real type/class/init and `pushi()`ing THAT
	 * SAME object - means `scopeis()`'s own later offset assignment
	 * (walking `block[Scope]`, this call's own real effect) reaches
	 * every earlier reference too, through the one shared Tinfo they
	 * already point at.
	 */
	if(i != nil && i->istemp &&
	   (i->block == Scope || (cmode && i->class == Parameter))){
		/* the placeholder hides an earlier declaration in this block */
		if(!cmode && Scope > 0 && i->next != nil && !i->next->istemp &&
		   i->next->block == Scope && i->next->class != External &&
		   t->class != External)
			diag(n, "redeclaration: %T %s to %T", i->next->t, s->name, t);
		i->istemp = 0;
		i->block = Scope;
		i->t = t;
		i->init = n->init;
		i->class = t->class;
		n->ti = i;
		pushi(i);
		if(cmode)
			c_bind_object(s, i);
		return i;
	}

	if(i != nil && i->block == Scope) {
		ok = 0;
		if(i->class == External && t->class == External)
			ok = 1;
		else
		if(i->class == Global && t->class == External)
			ok = 1;
		else
		if(i->class == Global && t->class == Global)
			ok = 1;
		else
		if(i->class == External && t->class == Global) {
			i->class = Global;
			ok = 1;
		}
		else
		/*
		 * `static void list(...);` (Internal, an explicit `static`
		 * prototype) followed later by `void list(...) {...}` (Global,
		 * the plain-no-keyword definition - `sclass`'s own default,
		 * parl.y) - tasm's own real trigger, unmodified (tasm.c's
		 * `list()`: a `static` forward declaration, then a definition
		 * that - ordinary, common C style - doesn't bother repeating
		 * `static` on the definition itself). Real C (C99 6.2.2p4-5:
		 * a declaration with no storage-class specifier is linked
		 * exactly as if `extern` had been written, and an `extern`-
		 * equivalent declaration following a prior INTERNAL-linkage
		 * one inherits that SAME internal linkage rather than
		 * conflicting with it) makes this legal and ordinary - `gcc`/
		 * `clang` both accept it silently. `i->class` is deliberately
		 * left at `Internal` here (not promoted to `Global`, unlike
		 * the External-to-Global case just above) - the whole point
		 * of the standard's own rule is that the LATER, unqualified
		 * declaration takes on the EARLIER one's linkage, never the
		 * other way around.
		 */
		if(i->class == Internal && t->class == Global)
			ok = 1;
		if(ok && typecmp(t, i->t, 5))
			return i;

		if(!(t->type == TFUNC && t->class == i->class))
			diag(n, "redeclaration: %T %s to %T", i->t, s->name, t);
		return new;
	}

	new->next = s->instance;
	s->instance = new;

	pushi(new);
	if(cmode)
		c_bind_object(s, new);

	return new;
}

/*
 * See atinfo()'s own port note just above on why this exists: resugars
 * each automatic local carrying a real C-style `= expr` initializer
 * (n->init, set by ivardecl's zinit) back into a plain `name = expr;`
 * assignment statement, so it can be spliced into the block's slist
 * right where the split-apart source would have put it (parl.y's
 * block/Tguard actions). n is autolist's OLIST chain of ONAME leaves;
 * returns the OLIST chain of synthesized OASGN statements in the same
 * left-to-right order, or nil if none of them had an initializer.
 *
 * Only the plain-scalar shape (zinit's `zexpr` alternative) is handled
 * here: the aggregate-literal shapes (`{1,2,3}`, `[i]expr`, `.tag expr`
 * - zelist's other alternatives, OILIST/OINDEX/a further OLIST of
 * member initializers) need the same member-by-member expansion
 * doinit() (init.c) already does for a *global*'s initializer - a real
 * feature this port hasn't extended to locals yet, so it's diagnosed
 * rather than silently mishandled as a single bad assignment.
 */
/*
 * expandinit(field, t, init): turn an already-typechecked `{...}`
 * initializer (`init`, an OILIST - or a plain scalar leaf, the
 * recursion's own base case) targeting `field` (an lvalue expression
 * node - ONAME for the top-level variable, or a synthesized ODOT/OIND
 * chain for a nested member/element) of type `t` into real assignment
 * code. Mirrors tasgninit()'s (init.c) own TARRAY/TADT/TUNION/
 * TAGGREGATE recursive structure - that function already validated
 * this exact shape (member/element count, per-slot type), so this
 * walk only has to trust it and emit stores, not re-diagnose.
 *
 * `field` must NEVER be aliased into more than one returned OASGN:
 * a Node reachable from two different parents in the final tree gets
 * walked - and, for an ODOT in particular, destructively rewritten in
 * place by tydot() (type2.c) - TWICE by fungen()'s single typechk()
 * pass, corrupting the second visit (see the long OTCHKED note just
 * below in localinit() for the concrete case this bit). So every
 * fan-out here (one iteration building one child) always dupn()s
 * `field` fresh for that one child, exactly like localinit()'s own
 * top-level loop already did for `lhs` before this helper existed.
 */
/*
 * expandinit()'s own header (above) already documents WHY every fan-
 * out here needs a fresh `dupn()` of `field` per child: tydot()
 * (type2.c) destructively rewrites an ODOT node IN PLACE once it's
 * typechecked (real array-to-pointer decay, `tmathop()`'s own note in
 * type.c). A single, SHALLOW `dupn(field)` is enough when `field`
 * itself is a plain leaf (ONAME - every top-level local array's own
 * real trigger, `int arr[3] = {...};`) - there's nothing further
 * underneath it TO alias. It stops being enough the moment `field` is
 * itself a multi-level chain (`ODOT`/`OIND` wrapping an ONAME - a real
 * ARRAY MEMBER nested inside a struct, `mbstate_t`'s own real trigger,
 * unmodified vix/ - text-util.c's `mbstate_t ps = {0};`, `mbstate_t`
 * == `{ long opaque[2]; }`): `dupn()`'s own shallow copy (misc.c) only
 * duplicates the TOP node - copies of a multi-element array's own
 * `field` (`ps.opaque`, built ONCE by the caller) all still share the
 * exact SAME underlying `ps` grandchild, so typecheck of the FIRST
 * array element's own `ps.opaque + 0` destructively rewriting that
 * shared `ps` (real array decay, going through the SAME ODOT-rewrite
 * path this file's own header already warned about) corrupts every
 * OTHER element's own copy too - confirmed the hard way: a genuinely
 * fresh, INDEPENDENT copy of the WHOLE chain, not just its own top
 * node, is what `field` actually needs whenever more than one
 * element/member will be built from it (every real caller in this
 * function already only ever has 0 or 1 explicit children when
 * `field` is a bare ONAME leaf - array/aggregate elements are the one
 * real, confirmed shape needing more than one).
 */
/*
 * A string literal as an `{...}` element list for an array initializer,
 * one OCONST per ELEMENT of the literal's own element type (strnode():
 * char, Alef rune = 2 bytes, C `L"..."` wchar_t = 4 bytes, stored
 * little-endian). Byte-per-element made `wchar_t s[] = L"ab";` a
 * 12-element array.
 */
static Node*
strelems(String *str)
{
	Node *chain, *c;
	Type *et;
	int i, k, w;
	long v;

	et = str->n.t != nil && str->n.t->next != nil ? str->n.t->next : builtype[TCHAR];
	w = et->size > 0 ? et->size : 1;
	chain = nil;
	for(i = 0; i + w <= str->len; i += w){
		v = 0;
		for(k = w - 1; k >= 0; k--)
			v = (v << 8) | (uchar)str->string[i + k];
		c = an(OCONST, nil, nil);
		c->t = et;
		c->ival = v;
		chain = chain == nil ? c : an(OLIST, chain, c);
	}
	return chain;
}

static Node*
dupchain(Node *n)
{
	Node *n1;

	if(n == nil)
		return nil;
	n1 = dupn(n);
	n1->left = dupchain(n->left);
	n1->right = dupchain(n->right);
	return n1;
}

static Node*
expandinit(Node *field, Type *t, Node *init)
{
	Node **ilist, *chain, *sub, *elt, *r;
	Type *comt, *member, **initialized;
	int i, j, cnt, found, ninitialized;

	/* `typedef struct T X; struct T {...}; X x = {...};`: the variable's type
	 * is still the typedef-time placeholder; resolve it before looking at
	 * its members. */
	if(t->type == TXXX && t->sym != nil && t->sym->ltype != nil)
		typesut(t);

	/* A character-array member may be initialized directly from a string
	 * literal (`Cell c = { .data = " " };`).  At top level localinit()
	 * already expands this representation into bytes, but nested members
	 * arrive here directly.  Treat both locations identically; otherwise
	 * the generic scalar path converts the string address to byte 1 and
	 * fills terminal cells with SOH characters. */
	if(t->type == TARRAY && init->type == OADDR &&
	   init->left != nil && init->left->type == ONAME){
		String *str;

		for(str = strdat; str != nil; str = str->next)
			if(str->n.sym == init->left->sym)
				break;
		if(str != nil)
			init = an(OILIST, strelems(str), nil);
	}

	/*
	 * `T x = macro_expanding_to(a, b);` - a real C comma expression
	 * (`aux_getn(L,n,w)`, `#define aux_getn(L,n,w) (checktab(L,n,(w)|
	 * TAB_L), luaL_len(L,n))`) whose OWN parenthesized shape, exactly
	 * like every other such site this session (OCOND's branches,
	 * OCAND/OCOR's operands, OASGN's own rhs, nlstmnt's whole
	 * statement), term's `'(' telist ')'` rule (parl.y) can't tell
	 * apart from a real Alef tuple literal at parse time - ltablib.c's
	 * own real trigger, unmodified Lua 5.4: `lua_Integer e =
	 * aux_getn(L, 1, TAB_RW);`. `ivardecl`'s own action (parl.y)
	 * "seeds" the initializer's `->t` with the declared variable's
	 * own type before typechecking it, but that seed is nil for a
	 * scalar target (`vardecl`'s own action never sets `->t` at all -
	 * confirmed via gdb) - the SAME nil either way, whether the
	 * initializer is a genuine mis-guessed tuple or a real `{...}`
	 * list - so type.c's own `case OILIST` always falls through to
	 * the generic "guess tuple" path here, leaving the node itself
	 * still untyped. This function's own fallback just below used to
	 * wrap that raw, still-broken node in `OTCHKED` (bypassing
	 * re-typecheck) unconditionally - the OUTER `OASGN` this returns
	 * then failed with "incompatible types: <scalar> = TZ" once
	 * fungen()'s own later `typechk()` pass walked back over it.
	 *
	 * Since this branch only ever runs when `t` (the declared
	 * variable's REAL, now fully-resolved type - localinit()'s own
	 * `derivetype()`, unlike `ivardecl`'s premature nil seed) is
	 * scalar (not MCOMPLEX/MARRAY), a genuine Alef tuple value could
	 * never correctly initialize it anyway - safe to unconditionally
	 * `detuple()` an `OILIST` initializer here too, the exact same
	 * reasoning as every other call site. `detuple()` itself already
	 * no-ops for anything that isn't `OILIST` (a real, ordinary scalar
	 * initializer, `int x = 5;`), so it's always safe to call.
	 *
	 * `detuple()` only fixes the tree SHAPE (`OLIST` -> `OCOMMA`) - it
	 * never computes a type, so a freshly-retagged node still has no
	 * real `->t` of its own yet (ivardecl's own premature `typechk()`,
	 * parl.y, ran on the OLD, still-mis-guessed shape, before this
	 * ever ran). `OTCHKED` (just below) deliberately bypasses
	 * re-typechecking its own operand - correct for every OTHER use
	 * here, where `init` already carries a real, trustworthy type from
	 * that earlier pass, but wrong immediately after detupling: a
	 * real `typechk()` call here is what actually computes OCOMMA's
	 * own `->t` (its rightmost element's type, type.c's own `case
	 * OCOMMA`) for the first time.
	 */
	/*
	 * `mbstate_t ps = {0};` - a real C99 short-brace initializer
	 * (real ISO C 6.7.9p21: fewer elements than the aggregate needs
	 * implicitly zero-fills the rest) whose OWN single element is
	 * itself an ARRAY-typed member (`mbstate_t` == `{ long
	 * opaque[2]; }`, cshim/wchar.h's own note) - vix/'s own real,
	 * unmodified trigger (text-util.c's own `mbrtowc()`-adjacent
	 * `mbstate_t ps = {0};`/`ps = (mbstate_t){0};`, both reaching
	 * here recursively via this function's own STRUCT-member branch,
	 * below, once `opaque`'s own member type is resolved). A bare
	 * scalar `0` (NOT an `OILIST`) landing here with `t` itself
	 * TARRAY is exactly that same short-brace idiom, one level
	 * removed - real C allows it for an array exactly as it does for
	 * a struct/union (`long arr[2] = 0;` on its own is NOT valid C,
	 * but `long arr[2] = {0};`/`{...}` IS, and the entry-check just
	 * below can't otherwise tell "a lone scalar initializing this
	 * array's first element, rest implicitly zero" apart from "the
	 * generic scalar fallback further down" without this). Wrapped
	 * into an equivalent one-element `OILIST` here so the real array-
	 * expansion loop (below) runs at all - the SAME loop's own zero-
	 * fill addition (its own note) is what actually supplies the
	 * implicit zeros for the remaining elements.
	 *
	 * `(1<<t->type) & (MCOMPLEX|MARRAY)` - not just `t->type ==
	 * TARRAY` - the identical gap one level further down: an ARRAY OF
	 * STRUCTS whose own short `{0}` recurses (the loop below, `sub =
	 * expandinit(elt, t->next, velt)`) into ONE element with `t->next`
	 * itself `TAGGREGATE` (a struct, not an array) and `velt` still
	 * the same bare, brace-less `0` - the entry check just below
	 * (`((1<<t->type)&(MCOMPLEX|MARRAY))==0`) already treats
	 * TARRAY/TAGGREGATE/TUNION/TADT uniformly as "recursable", but
	 * this wrap, checking `t->type == TARRAY` alone, didn't, so a
	 * bare `0` reaching a nested STRUCT/UNION/ADT element fell through
	 * to the generic scalar fallback instead - building a plain
	 * `OASGN(struct-typed field, 0)` and failing typecheck outright
	 * ("incompatible types: AGGR ... = INT"). Real, unmodified
	 * trigger: vix/main.c's own `ka_selections_rotate()`, a LOCAL
	 * `struct { Rotate *data; VixDACount count, capacity; }
	 * rotations[1] = {0};` (the same real, unmodified `da_push()`/
	 * `da_reserve()` dynamic-array idiom util.c's own top-level tables
	 * already use) - `rotations[0]` is itself a 3-member struct, one
	 * level past what the TARRAY-only check covered.
	 */
	/* `.v = e->v`, `.range = f()`: an aggregate-valued lvalue or call initialises an
	 * aggregate member as a whole, not as the first element of a brace list. */
	if((init->type == ONAME || init->type == ODOT || init->type == OIND || init->type == OCALL ||
	    init->type == OCOMMA || init->type == OCOND) &&
	   ((1<<t->type) & MCOMPLEX) != 0){
		typechk(init, 0);
		if(init->t != nil && init->t->type == t->type && init->t->size == t->size) {
			r = an(OASGN, field, an(OTCHKED, init, nil));
			r->ival = 1;
			return r;
		}
	}

	if(init->type != OILIST && ((1<<t->type) & (MCOMPLEX|MARRAY)) != 0)
		init = an(OILIST, init, nil);

	if(init->type != OILIST || ((1<<t->type) & (MCOMPLEX|MARRAY)) == 0) {
		if(init->type == OILIST) {
			init = detuple(init);
			typechk(init, 0);
		}
		r = an(OASGN, field, an(OTCHKED, init, nil));
		r->ival = 1;
		return r;
	}

	veccnt = 0;
	listcount(init->left, nil);
	ilist = malloc(sizeof(Node*)*veccnt);
	veccnt = 0;
	listcount(init->left, ilist);
	cnt = veccnt;

	chain = nil;
	if(t->type == TARRAY){
		/*
		 * `dx`, not a bare `i` - C99 designated array-initializer
		 * elements (`[OPTION_SHOW_SPACES] = ...,` - vix/'s own real,
		 * unmodified trigger, vix-cmds.c's own local `const int
		 * values[] = { [OPTION_SHOW_SPACES] = ..., ... };` lookup
		 * table) can override their own position, same as a
		 * designated STRUCT-field element (just below) can skip
		 * members or arrive out of order - `zelist`'s own `'[' expr
		 * ']' expr` alternative (parl.y) wraps such an element as
		 * `OINDEX(index, value)`, the exact shape native.c's own
		 * `designatedidx()` already resolves for a GLOBAL array
		 * initializer (six_global()'s own note there) - mirrored here
		 * inline (that helper lives in native.c, unreachable from
		 * this file, and reads raw `->ival` off an already-typechecked
		 * OCONST, whereas an element here is still a bare, not-yet-
		 * typechecked expression node - the one real difference,
		 * `con()`'s own untyped-constant shape matching what
		 * `elt = an(OIND, an(OADD, ...` below already builds from
		 * `i`) rather than shared, for the identical reason
		 * `writeinit()`'s own struct-field walk (just below) inlines
		 * `doinit()`'s (init.c) by-name member search instead of
		 * calling it directly (that helper is also `static` to its
		 * own file).
		 */
		long dx;

		dx = 0;
		for(i = 0; i < cnt; i++){
			Node *velt, *idx;

			velt = ilist[i];
			if(velt->type == OINDEX){
				idx = velt->left;
				if(idx->type == OCONV)
					idx = idx->left;
				if(idx->type != OCONST){
					diag(init, "designated array initialiser index "
						"must be a compile-time constant");
					break;
				}
				dx = idx->ival;
				velt = velt->right;
			}
			/*
			 * Plain element INDEX `dx`, not a pre-multiplied BYTE
			 * offset (`dx*t->next->size`, this line's own old shape) -
			 * `field` here is the array's own (TARRAY) ONAME, real
			 * C's array-to-pointer decay for OADD's own LHS - type.c's
			 * tmathop() ALREADY scales an integer added to a typed
			 * pointer by the pointee's own size (real C pointer
			 * arithmetic, the exact same scaling widenptroffset()'s
			 * own note in type.c documents), so pre-multiplying here
			 * TOO double-scaled every offset past the first - a real,
			 * confirmed bug this session found the hard way: any
			 * local array `{...}` initializer whose element size
			 * exceeds 1 byte (a plain `int arr[3] = {10,20,30}`, not
			 * just Lua 5.4's own real trigger, `ltm.c`'s local `static
			 * const char *const luaT_eventname[]` array) wrote every
			 * element but the first (`i==0`, where double-scaling is
			 * still 0) at 8x too far an offset, corrupting whatever
			 * stack memory happened to sit there instead and leaving
			 * the real slots themselves zeroed.
			 */
			elt = an(OIND, an(OADD, dupchain(field), con(dx)), nil);
			sub = expandinit(elt, t->next, velt);
			chain = chain == nil ? sub : an(OLIST, chain, sub);
			dx++;
		}

		/*
		 * Real C99's own short-brace rule (6.7.9p21) - fewer explicit
		 * elements than the array's own real declared size implicitly
		 * zero-fills every remaining one. `mbstate_t ps = {0};`'s own
		 * note (above, this function's own entry-check) is the ONE
		 * real trigger needing this (`opaque[2]` given a single `0`,
		 * `opaque[1]` left with no explicit element at all) - genuinely
		 * a separate gap from the entry-check's own wrapping fix: that
		 * one only makes the array-expansion loop run in the first
		 * place, this is what actually supplies the implicit zero for
		 * whatever it didn't cover. `t->next->size > 0` guards against
		 * a division by a genuinely zero-size element type (never real
		 * C, but `expandinit()`'s own recursive calls reach arbitrary
		 * member types) the same defensive way every other divide-by-
		 * element-size computation in this file already does.
		 */
		if(t->next->size > 0){
			long realcnt;

			realcnt = t->size / t->next->size;
			for(; dx < realcnt; dx++){
				elt = an(OIND, an(OADD, dupchain(field), con(dx)), nil);
				sub = expandinit(elt, t->next, con(0));
				chain = chain == nil ? sub : an(OLIST, chain, sub);
			}
		}
	}else{
		/*
		 * A designated initializer may move backwards in declaration
		 * order.  Therefore `comt` after the last explicit initializer is
		 * not a boundary between initialized and uninitialized members.
		 * Keep the actual member identities and zero precisely the members
		 * which were never named.  The old tail-only walk corrupted e.g.
		 *
		 *   (Iterator){ .pos=p, .piece=q, .start=a, .end=b, .text=c }
		 *
		 * by writing the explicit `.piece` and `.pos`, then zeroing both
		 * again because `.text` happens to be earlier in the declaration.
		 */
		initialized = malloc(sizeof(Type*) * (cnt > 0 ? cnt : 1));
		ninitialized = 0;
		/*
		 * C99 designated STRUCT-field initializer (`.field = value,` -
		 * parl.y's own `'.' stag '=' expr` alternative, added
		 * alongside Alef's native `.field value` spelling - see that
		 * grammar rule's own note). vix/'s own real trigger (a large,
		 * unmodified real C editor): `(Cell){ .data = ..., .len =
		 * len, .width = 1 }` - a real compound literal (decl.c's own
		 * compoundlit()) reaching THIS function via its Automatic
		 * branch. Left unhandled before, this function's own generic
		 * scalar fallback (just above) wrapped the raw, still-
		 * designator-wrapped `OINDEX` node itself in `OTCHKED` instead
		 * of its real VALUE (`->left`) - `OINDEX`'s own type is never
		 * a real value type, so the synthesized assignment came out
		 * as "incompatible types" against whatever the real field
		 * expected, confirmed via a plain local `KeyAction ka = {
		 * .func = myfunc };` (no compound literal involved at all -
		 * this bug predates and is independent of that feature).
		 * Mirrors `doinit()`'s (init.c) own by-name walk over `t`'s
		 * real member chain - the ORIGINAL Plan9 byte-writer this
		 * port's native backend otherwise shares no code with, but
		 * happened to already get this right - and this file's own
		 * `applyarray()`/`six_global()`'s (native.c) identical fix for
		 * the exact same gap in a GLOBAL's own initializer.
		 */
		comt = t->next;
		while(isanonbf(comt))
			comt = comt->member;
		for(i = 0; i < cnt; i++){
			elt = ilist[i];
			if(elt->type == OINDEX){
				Sym *dsym;

				dsym = elt->sym;
				comt = t->next;
				while(comt != nil){
					if(comt->tag != nil &&
					   strcmp(comt->tag->name, dsym->name) == 0)
						break;
					comt = comt->member;
				}
				if(comt == nil){
					diag(init, "%s not member of %T", dsym->name, t);
					break;
				}
				ilist[i] = elt->left;
			}
			if(comt == nil){
				diag(init, "too many initialisers for '%T'", t);
				break;
			}
			initialized[ninitialized++] = comt;
			/* The field can itself be an ODOT/OIND chain when this is a
			 * nested aggregate.  typecheck rewrites that chain in place, so
			 * every sibling needs a fully independent copy. */
			elt = an(ODOT, dupchain(field), nil);
			elt->sym = comt->tag;
			sub = expandinit(elt, comt, ilist[i]);
			chain = chain == nil ? sub : an(OLIST, chain, sub);
			for(;;){
				comt = comt->member;
				if(comt == nil || (comt->type != TFUNC && !isanonbf(comt)))
					break;
			}
		}

		/*
		 * Real C99's own short-brace rule (6.7.9p21) again - the exact
		 * same "implicitly zero-fill whatever explicit elements didn't
		 * cover" the TARRAY branch (above) already carries, missing
		 * here entirely: `comt` (just above) already ends up pointing
		 * at the first member NEVER given an explicit initializer
		 * (nil once every member has one) - a real, confirmed bug
		 * this session found the hard way, an ARRAY OF STRUCTS whose
		 * own short `{0}` only zeroed EACH ELEMENT's own FIRST member,
		 * leaving every member after it as uninitialised stack garbage
		 * instead of the 0 real C guarantees (vix/main.c's own real,
		 * unmodified trigger, `ka_selections_rotate()`'s local `struct
		 * { Rotate *data; VixDACount count, capacity; } rotations[1] =
		 * {0};` - `count`/`capacity` came back as whatever garbage
		 * already sat on the stack, not 0, confirmed via a poisoned-
		 * stack test that failed on exactly the second member).
		 *
		 * `t->type != TUNION` - a union's own members all share the
		 * SAME storage (real C, 6.7.9p10: initializing one member
		 * initializes the union's whole representation via that one
		 * member alone) - there IS no "the rest", unlike a struct/adt;
		 * walking `comt` any further here would synthesize a SECOND,
		 * bogus assignment through the union's other member(s), right
		 * on top of the first (found the hard way: `union { int ival;
		 * long nval; } u = {0};`, nested inside a local struct exactly
		 * like `local_nested_aggr_init.l`'s own `expdesc.u` - a real
		 * regression this same fix caused and fixed in the same pass,
		 * `nval`'s own synthesized ODOT reaching a "not member of"
		 * diag() typechecking a shape the DESIGNATED-element branch,
		 * above, was never meant to see here).
		 */
		for(member = t->next; t->type != TUNION && member != nil;
		    member = member->member){
			if(member->type == TFUNC || isanonbf(member))
				continue;
			found = 0;
			for(j = 0; j < ninitialized; j++)
				if(initialized[j] == member){
					found = 1;
					break;
				}
			if(found)
				continue;
			elt = an(ODOT, dupchain(field), nil);
			elt->sym = member->tag;
			sub = expandinit(elt, member, con(0));
			chain = chain == nil ? sub : an(OLIST, chain, sub);
		}
		free(initialized);
	}
	free(ilist);
	return chain;
}

/*
 * Finish a block-scope declaration list: ordinary locals go through
 * applytype/pushdcl/localinit; OPROTO entries (from localvar's
 * `vardecl zargs`) are file-visible prototypes via funproto.
 */
Node*
localdecls(Type *base, Node *list)
{
	Node *l, *r, *name, *args;

	if(list == nil)
		return nil;
	if(list->type == OLIST) {
		l = localdecls(base, list->left);
		r = localdecls(base, list->right);
		if(l == nil)
			return r;
		if(r == nil)
			return l;
		return an(OLIST, l, r);
	}
	if(list->type == OPROTO) {
		name = list->left;
		args = list->right;
		applytype(base, name, 0);
		funproto(name, args);
		return nil;
	}
	applytype(autotypeof(base, list), list, 0);
	applyalign(list);
	pushdcl(list, Automatic);
	applyasmreg(list);
	return localinit(list);
}

Node*
localinit(Node *n)
{
	Node *l, *r, *a, *lhs, *vla;

	if(n == nil)
		return nil;
	if(n->type == OLIST) {
		l = localinit(n->left);
		r = localinit(n->right);
		if(l == nil)
			return r;
		if(r == nil)
			return l;
		return an(OLIST, l, r);
	}
	if(n->type != ONAME)
		return nil;

	/*
	 * C99 VLA: emit alloca before any initializer.  The slot holds a
	 * pointer to the runtime-sized storage (scopeis reserved 8 bytes).
	 */
	vla = nil;
	if(n->t != nil && n->t->type == TARRAY && n->t->size == 0 && n->t->dcltree != nil) {
		lhs = an(ONAME, nil, nil);
		lhs->sym = n->sym;
		derivetype(lhs);
		vla = an(OVLA, n->t->dcltree, lhs);
		vla->t = builtype[TVOID];
	}

	if(n->init == nil)
		return vla;
	/* A block-scope static has static storage duration.  Its initializer
	 * belongs in object data, not in an assignment executed whenever
	 * control enters the block. */
	if(n->ti != nil && n->ti->class == Internal)
		return vla;

	a = n->init;
	if(a->type == OLIST || a->type == OINDEX)
		diag(n, "aggregate initialisation of an automatic variable is not supported");

	/*
	 * derivetype() (type2.c), not a hand-filled ->t/->ti: exactly what
	 * term's own `name` alternative does for every other plain
	 * identifier reference (parl.y) - reads the declaration's Tinfo
	 * back off sym->instance, which atinfo() (just above) already
	 * populated by the time this runs (block's final action, strictly
	 * after autolist has fully parsed and pushdcl()'d it).
	 */
	lhs = an(ONAME, nil, nil);
	lhs->sym = n->sym;
	derivetype(lhs);

	n->init = nil;

	/*
	 * A real `{...}`-list initializer (`type name = {a, b, c};` -
	 * lcode.c's own real `static const expdesc ef = {VKINT, {0},
	 * NO_JUMP, NO_JUMP};`) - ivardecl's own action (parl.y) now seeds
	 * `a->t` with the declared type BEFORE typechecking it (see that
	 * rule's own note), so by the time `a` reaches here it's already
	 * gone through type.c's own real `case OILIST`/`tasgninit()` path:
	 * a genuine TAGGREGATE/TUNION/TADT type, its own members walked
	 * IN ORDER, each element already type-checked/coerced against the
	 * matching member's own type. expandinit() (just above) turns
	 * that into real CODE - member/element-by-element assignment,
	 * recursing one level deeper (via `comt->tag`/`t->next` walks
	 * identical to tasgninit()'s own, in init.c) whenever a member is
	 * ITSELF a nested `{...}` (`expdesc`'s own `union u;` field,
	 * initialized by the inner `{0}` - a plain OASGN would see an
	 * un-expanded OILIST there and fail typecheck as "incompatible
	 * types", since an OILIST is a syntax shape, not a real rvalue).
	 */
	if(a->type == OILIST) {
		r = expandinit(lhs, lhs->t, a);
		if(vla != nil)
			return an(OLIST, vla, r);
		return r;
	}

	/*
	 * `T name[] = "text";` (a STRING LITERAL initializer, not a
	 * `{...}` list - the OTHER real shape an array-typed local's own
	 * initializer can take) - loadlib.c's own real trigger,
	 * unmodified Lua 5.4: `static const char dummy[] =
	 * "01234567890";`. Falling through to the plain `OASGN` this
	 * function's own tail (just below) builds for every other shape
	 * would try to assign the whole ARRAY as one value - illegal in
	 * real C too (arrays are non-modifiable lvalues outside their own
	 * declaration) - "not an l-value" fired instead of ever reaching
	 * codegen.
	 *
	 * A string-literal initializer's real semantics are a BYTE COPY
	 * into the array's own storage, not an assignment - exactly what
	 * `expandinit()`'s own `{...}`-list handling already does,
	 * element by element. Reused here as-is by building an
	 * EQUIVALENT synthetic `{...}` list - one `OCONST` per byte of
	 * the literal's own real text (`strdat`'s own matching `String`,
	 * found by `->sym` - `decl.c`'s own strnode() already links every
	 * literal onto this same list) - instead of teaching a second,
	 * parallel byte-copy code path.
	 */
	if(lhs->t->type == TARRAY && a->type == OADDR && a->left->type == ONAME){
		String *str;

		for(str = strdat; str != nil; str = str->next)
			if(str->n.sym == a->left->sym)
				break;
		if(str != nil){
			a = an(OILIST, strelems(str), nil);
			r = expandinit(lhs, lhs->t, a);
			if(vla != nil)
				return an(OLIST, vla, r);
			return r;
		}
	}

	/*
	 * OTCHKED (parl.h/type.c: `case OTCHKED: *n = *l; return 0;`,
	 * used the same way throughout type.c/type2.c/type3.c whenever
	 * an already-typechecked subtree gets reused/moved rather than
	 * built fresh): `a` was already typechecked and rewritten once,
	 * immediately, by ivardecl's own action (parl.y) - the very same
	 * call every OTHER vardecl initializer gets, automatic or not.
	 * fungen()'s single `typechk(body, 0)` pass (codegen_c.c) will
	 * still walk back over this synthesized OASGN once the block
	 * splices it in below, and typechk() is not idempotent for
	 * every node shape: confirmed for real compiling Lua's own
	 * `global_State *g = L->l_G;` (lmem.c) - tydot()'s own offset-0
	 * member-access shortcut (type2.c) rewrites an ODOT node into a
	 * plain OIND in place on its FIRST pass (correct: "the member's
	 * storage, reinterpreted"), which a SECOND, uninformed pass over
	 * that now-plain-looking OIND reads as a literal second
	 * dereference instead, silently producing the wrong type
	 * (`L`'s own pointee type instead of the member's). Wrapping
	 * `a` here - not `lhs`, which is fresh and must still typecheck
	 * normally - makes the second pass a harmless pass-through
	 * instead.
	 */
	r = an(OASGN, lhs, an(OTCHKED, a, nil));
	/*
	 * Initializing store: a const object may be written exactly once
	 * here. typechk's OASGN skips the read-only diagnostic when ival
	 * is set.
	 */
	r->ival = 1;
	if(vla != nil)
		return an(OLIST, vla, r);
	return r;
}

ulong
align(ulong val, Type *t)
{
	ulong size, slop;
	Type *p;

	/* look for the base type */
	for(p = t; p; p = p->next)
		if(p->align)
			break;

	if(p == 0 || t->size == 0)
		return val;

	/* Values at least as wide as long long use the data model's long-long
	 * alignment.  This also repairs derived C-compatible types whose copied
	 * alignment metadata is narrower than the underlying value. */
	size = t->size >= builtype[TLINT]->size ? builtype[TLINT]->align : p->align;
	if(t->alignreq > size)		/* _Alignas / aligned(N) */
		size = t->alignreq;
	slop = val%size;
	if(slop == 0)
		return val;

	return val + (size-slop);
}

/*
 * Assign scope and supply rounded frame offsets for auto/parameter space
 */
void
scopeis(const CompilationContext *context, int type)
{
	Tinfo *t;
	const TargetInfo *info;

	if(context == nil || context->target_info == nil)
		fatal("scopeis: contexto de compilação sem TargetInfo");
	info = context->target_info;

	for(t = block[Scope]; t; t = t->dcllist) {
		/* Preserve a storage class explicitly fixed by the declaration.
		 * Treating Internal as Automatic turns a static into a fresh,
		 * uninitialized stack slot on every call. External needs the
		 * exact same protection, for the exact same reason: a block-
		 * scope `extern T x[];` (real, ordinary C - bringing an
		 * already-existing FILE-SCOPE global, possibly defined in a
		 * whole different translation unit, into a function's own
		 * scope, tasm's own real trigger, unmodified - macro.c's
		 * `read_table()`: `extern ushort Ihash[];` for the `Ihash`
		 * array genuinely defined, at its real MAXIHASH*sizeof(ushort)
		 * size, in tasm.c) must keep referring to THAT SAME storage,
		 * never a fresh local. Before this fix, falling through to
		 * `case Automatic:` below carved out a phantom stack slot for
		 * it instead, sized from this incomplete `T x[]` declaration's
		 * own (unspecified/zero) size - confirmed catastrophic, not
		 * just wrong, the hard way: `Ihash[i] = ...` in the loop right
		 * after this exact declaration kept writing through anyway,
		 * for `i` up to the real MAXIHASH (1024, from tasm.h), 2 bytes
		 * each - straight past that undersized phantom slot and into
		 * the saved `%rbp`/return address below it, corrupting the
		 * frame and segfaulting several calls later. `islocalvar()`
		 * (native.c) already trusts `ti->class` exclusively to tell a
		 * real local from everything else - leaving `t->class` alone
		 * here is what lets its own existing, already-correct
		 * `nodeclass(n) == External` branch (gen_expr()'s ONAME case)
		 * take over instead: a real cross-file relocation against the
		 * symbol's own name, no local offset baked in at all - exactly
		 * how a file-scope `extern` reference to another file's global
		 * already works, just reached from inside a function body this
		 * time instead of from the top level. */
		if(t->class == Internal || t->class == External)
			continue;
		t->class = type;
		/*
		 * `typedef struct S S; ... struct S {...};` (real C's own
		 * forward-then-complete idiom, `luaL_Buffer` in lauxlib.h):
		 * every USE of the typedef name gets its OWN fresh TXXX copy
		 * (rawlex()'s own Ttypename case) snapshotting whatever
		 * `sym->ltype` held at THAT lex point, tagged with `->sym`
		 * back to the tag for later resolution (buildtype()'s own
		 * port note). A member access lazily resolves that shell
		 * through typechk()'s own generic `if(n->t->type==TXXX)
		 * typesut(n->t)` epilogue - but a local's declared type never
		 * passes through typechk() at all, so a `luaL_Buffer msg;`
		 * declared ANY time after the struct itself completes still
		 * carries the STALE, zero-sized incomplete shell here. Real,
		 * confirmed catastrophe, the exact same shape this function's
		 * own VLA comment (above) already documents for a different
		 * trigger: `frame += t->t->size` with a stale size-0 TXXX
		 * carves out a phantom zero-byte stack slot, so THIS local
		 * and the next one silently alias the same offset - a real
		 * `luaL_Buffer` (>1KB, its own trailing `char[]` buffer)
		 * written through then overruns straight into whatever's
		 * next on the frame. Resolve it the same way every other
		 * TXXX-tolerant call site in this codebase already does
		 * before trusting `->size`.
		 */
		if(t->t->type == TXXX)
			typesut(t->t);
		switch(type) {
		case Parameter:
			params = align(params, builtype[TINT]);
			t->offset = params;
			params += t->t->size;

			/* Adjust offset within int for smaller types */
			switch(t->t->type) {
			default:
				break;

			case TSINT:
			case TSUINT:
				t->offset += info->short_parameter_offset;
				break;

			case TCHAR:
				t->offset += info->char_parameter_offset;
				break;
			}
			break;

		case Automatic:
			/*
			 * C99 VLA (`T a[n];`, size 0 + dcltree = count expr):
			 * reserve an 8-byte pointer slot; the real storage is
			 * alloca'd when the declaration is reached (localinit).
			 */
			if(t->t->type == TARRAY && t->t->size == 0 && t->t->dcltree != nil) {
				frame = align(frame, builtype[TLINT]);
				frame += builtype[TLINT]->size;
				t->offset = -frame;
				break;
			}
			/* the slot's address is rbp - frame: align the END
			 * (it was the start, misaligning `_Alignas(16) char b[3]`) */
			frame += t->t->size;
			frame = align(frame, t->t);
			t->offset = -frame;
			break;
		}
	}
}

Type*
boundtype(Type *poly, Type *pt)
{
	Type *f;

	for(f = poly->param; f; f = f->next)
		if(f->sym == pt->sym)
			break;
	if(!f)
		f = pt;
	return f;
}

/*
 * Push declarations onto the scope chains
 */
void
pushdcl(Node *n, int s)
{
	Tinfo *ti;

	if(n == nil)
		return;

	switch(n->type) {
	default:
		pushdcl(n->left, s);
		pushdcl(n->right, s);
		break;

	case OFUNC:
	case OAGDECL:
	case OUNDECL:
	case OADTDECL:
	case OSETDECL:
		break;

	case OPROTO:
		ti = malloc(sizeof(Tinfo));
		memset(ti, 0, sizeof(Tinfo));
		ti->t = n->t;
		ti->s = 0;
		pushi(ti);
		break;

	case ONAME:
		/*
		 * `n->ti =`, not a bare call discarding the result: atinfo()
		 * (this file) already sets `n->ti` itself, internally, to a
		 * FRESH Tinfo it just malloc'd - but for a valid REDECLARATION
		 * (an `extern` forward declaration followed by the real
		 * definition, or a repeated identical `extern` - its own
		 * `if(ok && typecmp(...)) return i;` branch) it returns the
		 * EXISTING, ALREADY-REGISTERED Tinfo instead, specifically so
		 * every occurrence of the same real declaration shares ONE
		 * Tinfo object - a distinction every caller here used to throw
		 * away by ignoring the return value, silently keeping its own
		 * fresh (but semantically redundant) one instead. Found via
		 * native.c's own globals[]/globaloff(): its dedup key now
		 * includes `Tinfo*` (see its own note on why: two DIFFERENT
		 * `static` locals sharing one spelling need to be told apart),
		 * which depends on every occurrence of the SAME real
		 * declaration genuinely sharing the SAME Tinfo - real trigger:
		 * y.tab.c's own generated `YYSTYPE yylval;` (declared via both
		 * an `extern` forward reference and its real definition in the
		 * same file) came out registered TWICE, under the identical
		 * exported name, once per Tinfo - `alef-ld`'s own "symbol 'yylval'
		 * defined more than once" the first time anything actually
		 * checked for it.
		 */
		n->ti = atinfo(n, n->t);
		if(opt('s'))
			print("d<%d> %s %T %s \n",
			Scope, sclass[n->ti->class], n->t, n->sym->name);
		break;
	}
}

void
chani(Type *t, Node *n)
{
	typechk(n, 0);
	rewrite(n);

	if(n->type != OCONST || n->ival <= 0)
		diag(n, "channel buffer size must be positive constant");

	t->nbuf = n->ival;
}

static int
argcmp(Node *proto, Node *call)
{
	if(proto == nil && call == nil)
		return 0;

	if(proto && call == nil)
		return 1;

	if(proto == nil && call)
		return 1;

	switch(proto->type) {
	case OLIST:
		if(call->type != OLIST)
			return 1;
		if(argcmp(proto->left, call->left))
			return 1;
		if(argcmp(proto->right, call->right))
			return 1;
		break;

	case OVARARG:
		if(call->type == OVARARG)
			break;
		return 1;

	case ONAME:
	case OPROTO:
	case OADTARG:
		if(typecmp(proto->t, call->t, 5) == 0)
			return 1;
	}
	return 0;
}

/*
 * Compare function prototypes
 */
static int
isunproto(Node *l)
{
	return l != nil && l->type == OVARARG && l->ival == 1;
}

int
protocmp(Node *a, Node *b)
{
	if(typecmp(a->t, b->t, 5) == 0)
		return 1;

	/* `T f();` is compatible with any later prototype (C99 6.7.5.3) */
	if(isunproto(a->left) || isunproto(b->left))
		return 0;

	if(a->left == nil && b->left == nil)
		return 0;

	return argcmp(a->left, b->left);
}

/*
 * `extern __typeof(old) new __attribute__((weak, alias("old")));` -
 * musl's `weak_alias(old, new)` (src/include/features.h), the one and
 * only place musl uses `__typeof`. `new` is declared with `old`'s own
 * type (a prototype-only declaration, exactly like the `extern T new;`
 * it stands for) and - when the `alias("...")` attribute was seen
 * (lex.c's scanattr()) - recorded in aliases[], for the backend to
 * define `new` at `old`'s own address (weak when the `weak` attribute
 * accompanied it). Without an `alias` attribute this is a plain
 * redeclaration of `new` with `old`'s type.
 */
Node*
aliasdecl(int class, Sym *old, Sym *new)
{
	Node *n;
	Type *t;

	if(old->instance == nil) {
		diag(nil, "__typeof(%s): %s is not declared", old->name, old->name);
		gnuweak = 0;
		gnualias[0] = 0;
		return nil;
	}
	t = malloc(sizeof(Type));
	*t = *old->instance->t;
	t->class = class;

	n = an(ONAME, nil, nil);
	n->sym = new;
	n->t = t;
	if(t->type == TFUNC) {
		n->left = t->proto ? t->proto->left : nil;
		t->proto = n;
	}
	n->ti = atinfo(n, t);

	if(gnualias[0] != 0) {
		if((naliases & 63) == 0)
			aliases = realloc(aliases, (naliases + 64) * sizeof(Alias));
		aliases[naliases].name = new->name;
		aliases[naliases].target = strdup(gnualias);
		aliases[naliases].weak = gnuweak;
		naliases++;
	}
	gnuweak = 0;
	gnualias[0] = 0;
	return n;
}

Node*
simpledecl(Type *type, Node *vars)
{
	/* Declaration of type in member list only */
	if(vars == 0) {
		vars = an(OTYPE, nil, nil);
		vars->t = type;
		return vars;
	}

	/* Fold array expressions and tag var decls by type */
	rewrite(vars);
	applytype(autotypeof(type, vars), vars, 0);
	applyalign(vars);
	declalign = 0;
	declthread = 0;
	declvis = 0;
	declctor = 0;
	declinline = 0;

	return vars;
}

/*
 * `decl`'s own `tname ':' expr ';'` note (parl.y) has the full real-
 * world trigger. Only the ANONYMOUS form (no declarator at all) - a
 * NAMED bitfield needs real per-bit storage this port doesn't
 * implement, and never reaches here (no grammar alternative accepts
 * one). Since nothing can ever read an anonymous bitfield by name
 * (there is no name), all this needs to get right is how many bytes
 * of pure PADDING it contributes to the enclosing struct/union's own
 * layout - built as an ordinary, synthetically-named `char [N]`
 * member (`strnode()`'s own `.sN` naming convention, just below in
 * this same file, is the identical idea for a string literal's own
 * synthetic global) and handed to `simpledecl()` exactly the way a
 * real `char .bfN[nbytes];` declarator would be - reusing 100% of the
 * existing member-layout machinery (`applytype()`/`agunshape()`),
 * rather than hand-building a Type's own size/offset directly.
 */
Node*
anonbitfield(Type *type, Node *width)
{
	static int bfcount;
	char name[32];
	long nbits;
	Node *n, *r;

	if(!inaggrbody()) {
		diag(width, "anonymous bitfield outside aggregate body");
		return nil;
	}

	typechk(width, 0);
	rewrite(width);
	if(width->type != OCONST || ((1<<width->t->type)&MINTEGRAL) == 0) {
		diag(width, "bitfield width must be constant");
		return nil;
	}
	nbits = width->ival;
	if(nbits < 0) {
		diag(width, "negative bitfield width");
		return nil;
	}
	if(nbits > 8*(long)type->size) {
		diag(width, "bitfield width %ld exceeds the size of its type", nbits);
		return nil;
	}

	/*
	 * A real (unnamed) bitfield member: packed with its neighbours by
	 * the same SysV layout as named ones (type3.c), skipped by
	 * initializers (isanonbf()). It used to be a char array, which
	 * broke packing (`int c:4, :4, d:8;` spread over 3 bytes) and
	 * consumed an initializer. Width 0 (`int :0;`) closes the current
	 * storage unit: bitw BFZERO (type3.c).
	 */
	sprint(name, ".bf%d", bfcount++);
	n = an(ONAME, nil, nil);
	n->sym = enter(name, 0);
	r = simpledecl(type, n);
	if(n->t != nil) {
		n->t = tmcpy(n->t);
		n->t->bitw = nbits ? nbits : BFZERO;
	}
	return r;
}

/* An unnamed bitfield member (anonbitfield()): no storage for values,
 * never takes an initializer. */
int
isanonbf(Type *m)
{
	return m != nil && m->bitw != 0 && m->tag != nil &&
		strncmp(m->tag->name, ".bf", 3) == 0;
}

/*
 * `int _flags2:24;` - a real NAMED bitfield (glibc's own
 * `struct _IO_FILE`, `bits/types/struct_FILE.h` - a field that used
 * to be a plain `int` in older glibc, real trigger: compiling
 * anything that pulls in the real `<stdio.h>` broke the instant this
 * glibc version's header got a bitfield where it never had one
 * before). `anonbitfield()`'s own note just above already explains
 * why a NAMED bitfield is a substantially bigger feature (real
 * per-bit read/write, with masking, in both backends) than this
 * project implements - still true, and still not implemented here
 * either. What's DIFFERENT about this real trigger from the anonymous
 * case: every real caller of this (glibc's own struct definitions)
 * only ever needs `FILE` to PARSE and lay out correctly so that a
 * `FILE*` - always used opaquely, dereferenced only by glibc's own
 * compiled functions, never by anything this project's own frontend
 * ever generates code for - has the right byte offsets for whatever
 * comes AFTER it in the struct. Nothing in this codebase's own real
 * trigger set ever reads or writes `_flags2` (or any other named
 * bitfield) BY NAME. So: give the name real, ordinary storage (a
 * synthetic `char _flags2[nbytes];` occupying exactly the bytes real C
 * would have given the bitfield - same nbits-to-nbytes math
 * `anonbitfield()` already uses), so every LATER member's offset
 * still lands right, while any actual attempt to read/write THROUGH
 * that name (which would need real per-bit masking this project
 * doesn't have) fails typecheck loudly - a `char[N]` used where an
 * `int` bitfield-width value is expected - rather than silently
 * computing the wrong bits. Not a real fix for named bitfields in
 * general, just enough to keep parsing/laying out a real struct that
 * merely CONTAINS one, the same scope `anonbitfield()` already drew
 * for the anonymous case.
 */
Node*
namedbitfield(Type *type, Node *decl, Node *width)
{
	long nbits, nbytes;
	Node *r;

	if(!inaggrbody()) {
		diag(width, "named bitfield outside aggregate body");
		return nil;
	}
	if(decl->type != ONAME || decl->left != nil) {
		diag(width, "named bitfield declarator must be a plain identifier");
		return nil;
	}

	typechk(width, 0);
	rewrite(width);
	if(width->type != OCONST || ((1<<width->t->type)&MINTEGRAL) == 0) {
		diag(width, "bitfield width must be constant");
		return nil;
	}
	nbits = width->ival;
	if(nbits <= 0) {
		diag(width, "named bitfield width must be positive");
		return nil;
	}
	if(nbits > 8*(long)type->size) {
		diag(width, "bitfield width %ld exceeds the size of its type", nbits);
		return nil;
	}
	nbytes = (nbits+7)/8;
	(void)nbytes;

	/*
	 * A real bitfield: an ordinary member of its DECLARED type whose Type
	 * carries the width (unshape() packs it, tydot() reads/writes it
	 * through an OBITF node). The Type is copied first - `decl->t` is
	 * otherwise the shared builtin.
	 */
	r = simpledecl(type, decl);
	if(decl->t != nil) {
		decl->t = tmcpy(decl->t);
		decl->t->bitw = nbits;
	}
	return r;
}

/*
 * `xtname`'s own `Tbuiltinvalist` note (parl.y) and `lex.c`'s own
 * keyword-table entry have the full real-world trigger
 * (`typedef __builtin_va_list va_list;`, musl's real
 * <bits/alltypes.h>). Builds the exact same 24-byte, TAGGED
 * aggregate `include/cshim/stdarg.h`'s own real, already-tested
 * `aggr va_list { lint b[3]; }` produces - by calling the SAME
 * `buildtype()`/`simpledecl()` a real `aggr Tag {...}` body goes
 * through (`typespec`'s own `Taggregate ztag '{' memberlist '}'`
 * alternative is the verbatim model, tag included), just with the
 * member list AND the tag built directly in C instead of parsed -
 * not by hand-deriving the Type's own size/align/member fields, which
 * would only ever be a separate, unverified copy of a layout this
 * project already trusts. `lint b[3]` (three 8-byte machine words),
 * NOT `byte b[24]` despite the identical 24-byte size - `stdarg.h`'s
 * own header note has the full story on a real, already-found-and-
 * fixed bug this exact shape once had: `byte` gives the whole
 * aggregate 1-byte alignment, but `native.c`'s own OVASTART/OVAARG
 * code needs the real 8-byte ABI alignment whenever a `va_list` is
 * embedded inside another aggregate (Plan9-style `Fmt`'s own
 * `va_list args;` field) - `lint`'s own 8-byte alignment is what
 * makes that correct.
 *
 * TAGGED "va_list" directly, not anonymous - a real, confirmed
 * mistake an EARLIER version of this function made (anonymous, on
 * the theory that `agunshape()`'s own `OAGDECL` case, type3.c, would
 * assign the tag once `typedef __builtin_va_list va_list;` ran):
 * `agunshape()` only ever fires while `buildtype()` walks a NEW
 * aggregate's own MEMBER list (a member that's itself a nested
 * struct declaration) - never on the outer type when some LATER,
 * separate statement merely aliases it to a new name. `newtype()`
 * (this same file, the actual function invoked for a plain `typedef
 * X Name;`) never touches `tspec->tag` either for that shape - it
 * only ever COMPARES against it (`tspec->tag == sym`, this
 * function's own header note further up), to detect the tag and the
 * alias are ALREADY the identical symbol and skip redundant work.
 * Confirmed by a real functional test, not just successful parsing:
 * `native.c`'s own varargs codegen (`isvalisttype()`) recognizes a
 * `va_list` purely by `t->tag->name == "va_list"` - an anonymous
 * type typedef'd to that name afterward NEVER actually acquires that
 * tag, so a real `va_start`/`va_arg`/`va_end` sequence using it
 * failed with "tipo de 24 bytes ainda não suportado" (the generic
 * fallback for a same-sized type native.c doesn't specifically
 * recognize) even though parsing alone had looked completely clean.
 * Building this WITH "va_list" as its own real tag from the start -
 * exactly how `aggr va_list {...}` itself would, since that IS a
 * tagged declaration, never an anonymous-plus-typedef one - means
 * `buildtype()`'s own existing `sym->ltype = t` assignment (it
 * already does this whenever a tag is present) does every bit of the
 * real binding work, immediately, no later `typedef` statement
 * required to complete it (harmless when one IS still written, the
 * real, only trigger found: `newtype()`'s own early-return check
 * above finds tag and alias already the same symbol and does
 * nothing further, exactly as it already does for `typedef union Foo
 * {...} Foo;`).
 *
 * Cached (`static Type *t`): every mention of `__builtin_va_list` in
 * the same file should share the identical Type object, the same way
 * `builtype[]`'s own basic types already do.
 */
Type*
builtinvalisttype(void)
{
	static Type *cached;
	Node *body, *decl, *tag;
	Sym *s;

	if(cached != nil)
		return cached;

	s = cmode ? entertag("va_list") : enter("va_list", 0);
	s->lexval = Ttypename;

	body = an(ONAME, an(OARRAY, litcon(3, 1), nil), nil);
	body->sym = enter(".vb", 0);
	body = simpledecl(builtype[TLINT], body);

	tag = an(ONAME, nil, nil);
	tag->sym = s;

	decl = an(OAGDECL, an(OLIST, tag, nil), body);
	buildtype(decl);
	cached = decl->t;

	/*
	 * `ztname`'s own `Ttypename '{' memberlist '}' { nextistid($2.s);
	 * }` alternative (`typedef union Value {...} Value;`, its own
	 * note has the full mechanism) is the exact same shape one level
	 * up: a tag just got marked `Ttypename` (right above), and the
	 * VERY NEXT token in the real source is that same spelling again
	 * - `typedef __builtin_va_list va_list;`'s own trailing `va_list`
	 * - needing to lex as a plain `Tid` (`vardecl`'s own start) rather
	 * than as another type reference. Confirmed necessary by a real
	 * parse failure, not assumed: without this, `newtype()`'s own
	 * caller (`typedeflist`) saw a bare `Ttypename` where `vardecl`
	 * only ever accepts `Tid`, and the whole `typedef` failed to
	 * parse ("syntax error near symbol 'va_list'") despite the type
	 * itself having built correctly moments before.
	 */
	nextistid(s);

	return cached;
}

/*
 * C99 `T _Complex` is a two-member aggregate `{ T __re; T __im; }` tagged
 * `__complex_<kind>`, which is also its SysV layout (and, for float and
 * double, its register classification). iscomplex() recognises it by tag.
 */
Type*
complextype(Type *elem)
{
	static Type *cache[3];
	static char *names[3] = { "__complex_f", "__complex_d", "__complex_l" };
	Node *body, *re, *im, *decl, *tag;
	Sym *s;
	Type *t;
	int k;

	switch(elem->type){
	case TSFLOAT: k = 0; break;
	case TLFLOAT: k = 2; break;
	default: k = 1; break;
	}
	if(cache[k] != nil){
		/* fresh copy: `tname` stamps the storage class onto the result */
		t = abt(TXXX);
		*t = *cache[k];
		return t;
	}

	s = cmode ? entertag(names[k]) : enter(names[k], 0);
	s->lexval = Ttypename;

	re = an(ONAME, nil, nil);
	re->sym = enter("__re", 0);
	re = simpledecl(elem, re);
	im = an(ONAME, nil, nil);
	im->sym = enter("__im", 0);
	im = simpledecl(elem, im);
	body = an(OLIST, re, im);

	tag = an(ONAME, nil, nil);
	tag->sym = s;
	decl = an(OAGDECL, an(OLIST, tag, nil), body);
	buildtype(decl);
	cache[k] = decl->t;
	t = abt(TXXX);
	*t = *cache[k];
	return t;
}

/*
 * GNU `__int128` / `unsigned __int128` (`__int128_t`, `__uint128_t`): a
 * two-member aggregate `{ unsigned long __lo; long __hi; }` tagged
 * `__int128_s` / `__int128_u`, 16-aligned - the SysV layout and register
 * classification of GCC's own __int128 (two INTEGER eightbytes). Its
 * operators become calls to the __alef_i128_* helpers (type.c i128op()),
 * the same way _Complex arithmetic is lowered.
 */
Type*
int128type(int uns)
{
	static Type *cache[2];
	Node *body, *lo, *hi, *decl, *tag;
	Sym *s;
	Type *t;

	uns = uns != 0;
	if(cache[uns] == nil){
		s = entertag(uns ? "__int128_u" : "__int128_s");
		s->lexval = Ttypename;
		lo = an(ONAME, nil, nil);
		lo->sym = enter("__lo", 0);
		lo = simpledecl(builtype[TLUINT], lo);
		hi = an(ONAME, nil, nil);
		hi->sym = enter("__hi", 0);
		hi = simpledecl(builtype[uns ? TLUINT : TLINT], hi);
		body = an(OLIST, lo, hi);
		tag = an(ONAME, nil, nil);
		tag->sym = s;
		decl = an(OAGDECL, an(OLIST, tag, nil), body);
		buildtype(decl);
		cache[uns] = decl->t;
		cache[uns]->alignreq = 16;
	}
	t = abt(TXXX);
	*t = *cache[uns];
	return t;
}

/* 0: not __int128; 1: signed; 2: unsigned */
int
isi128(Type *t)
{
	Sym *s;

	if(t == nil || t->type != TAGGREGATE)
		return 0;
	s = t->origtag != nil ? t->origtag : t->tag;
	if(s == nil || strncmp(s->name, "__int128_", 9) != 0)
		return 0;
	return s->name[9] == 'u' ? 2 : 1;
}

static int
hasi128(Type *t, int depth)
{
	Type *m;

	if(t == nil || depth > 16)
		return 0;
	if(isi128(t))
		return 1;
	if(t->type == TARRAY)
		return hasi128(t->next, depth + 1);
	if(t->type == TAGGREGATE)
		for(m = t->next; m != nil; m = m->member)
			if(hasi128(m, depth + 1))
				return 1;
	return 0;
}

static Node*	i128fix(Node*, Type*);

/* the elements of an initializer list, in order, against `t`'s */
static void
i128fixlist(Node **p, Type *t, Type **m)
{
	Node *n;

	n = *p;
	if(n == nil)
		return;
	if(n->type == OLIST){
		i128fixlist(&n->left, t, m);
		i128fixlist(&n->right, t, m);
		return;
	}
	if(n->type == OINDEX || n->type == ODOT)	/* designators: left alone */
		return;
	if(t->type == TARRAY){
		*p = i128fix(n, t->next);
		return;
	}
	if(*m == nil)
		return;
	*p = i128fix(n, *m);
	*m = (*m)->member;
}

static Node*
i128fix(Node *i, Type *t)
{
	Node *e;
	Type *m;
	long v;

	if(isi128(t)){
		e = i;
		while(e->type == OCONV || e->type == OTCHKED)
			e = e->left;
		if(e->type != OCONST || (e->t != nil && (e->t->type == TFLOAT ||
		   e->t->type == TSFLOAT || e->t->type == TLFLOAT)))
			return i;
		v = e->ival;
		return an(OILIST, an(OLIST, con(v),
			con(v < 0 && (e->t == nil || ((1<<e->t->type) & MUNSIGNED) == 0) ? -1 : 0)), nil);
	}
	if(i->type != OILIST || (t->type != TARRAY && t->type != TAGGREGATE))
		return i;
	m = t->type == TAGGREGATE ? t->next : nil;
	i128fixlist(&i->left, t, &m);
	return i;
}

/*
 * A static initializer for an __int128 (or an array/struct holding one):
 * integer constants become the `{ lo, hi }` pair, sign-extended.
 */
Node*
i128fixinit(Node *init, Type *t)
{
	if(init == nil || !hasi128(t, 0))
		return init;
	return i128fix(init, t);
}

/* C mode: the __int128 type names (lex.c turns `unsigned __int128`) */
void
int128init(void)
{
	static char *names[] = { "__int128", "__int128_t", "__uint128_t" };
	Sym *s;
	int i;

	for(i = 0; i < 3; i++){
		s = enter(names[i], Ttypename);
		s->lexval = Ttypename;
		s->ltype = int128type(i == 2);
	}
}

int
iscomplex(Type *t)
{
	if(t == nil || t->type != TAGGREGATE)
		return 0;
	/* a member's type copy keeps the real tag in origtag (see parl.h) */
	return (t->tag != nil && strncmp(t->tag->name, "__complex_", 10) == 0) ||
		(t->origtag != nil && strncmp(t->origtag->name, "__complex_", 10) == 0);
}

/* Element (real) type of a complex type. */
Type*
cplxelem(Type *t)
{
	return at(t->next->type, 0);
}

/* A fresh automatic temporary of type `t`, as a referencable name node. */
Node*
cplxtemp(Type *t)
{
	static int ntemp;
	char buf[Strsize];
	Node *n, *ref;

	sprint(buf, ".cx%d", ntemp++);
	n = an(ONAME, nil, nil);
	n->sym = enter(buf, 0);
	n->t = tmcpy(t);
	n->t->class = Automatic;
	pushdcl(n, Automatic);
	/*
	 * Temporaries made while type-checking a whole function body (fungen())
	 * come after the enclosing block was already laid out by scopeis(), so
	 * reserve the slot now; a later scopeis() just reassigns it.
	 */
	frame = align(frame, n->t);
	frame += n->t->size;
	n->ti->class = Automatic;
	n->ti->offset = -frame;
	ref = an(ONAME, nil, nil);
	ref->sym = n->sym;
	derivetype(ref);
	/* the enclosing block's local list was taken at parse time */
	if(bodytyping)
		latetemps = latetemps == nil ? n : an(OLIST, latetemps, n);
	return ref;
}

/*
 * Function declaration
 */
/* functions with a body in this unit, for "defined twice" */
typedef struct Symlist Symlist;
struct Symlist
{
	Sym*	s;
	Symlist*	next;
};
static Symlist *defined;

void
fundecl(const CompilationContext *context, Type *basic, Node *name, Node *args)
{
	Sym *s;
	Type *t, *instance;
	Node *n, *proto;

	if(Scope != 0 || name->type != ONAME) {
		diag(name, "illegal function declaration");
		return;
	}

	for(n = name->right; n; n = n->left)
		basic = at(TIND, basic);

	name->right = nil;
	s = name->sym;
	/*
	 * An `inline` definition with neither `extern` nor an earlier
	 * declaration of the name is not the unit's external definition of
	 * the function: a local copy, laid down only when something refers
	 * to it (a header's inline functions, in every unit that includes
	 * it).
	 */
	if(cmode && declinline && basic->class == Global && s->instance == nil) {
		basic = tmcpy(basic);
		basic->class = Internal;
	}
	declinline = 0;
	if(!cmode) {
		Symlist *d;

		for(d = defined; d != nil; d = d->next)
			if(d->s == s) {
				diag(name, "function %s defined twice", s->name);
				break;
			}
		if(d == nil) {
			d = malloc(sizeof *d);
			d->s = s;
			d->next = defined;
			defined = d;
		}
	}
	declattrname(s->name);
	declvis = 0;
	declctor = 0;

	proto = dupn(name);
	proto->left = args;
	proto->right = nil;
	proto->t = at(TFUNC, basic);

	curfunc = proto;		/* For return typechecking */

	/* Check for prior real declarations of this name (not istemp
	 * parameter placeholders - see solidinstance()). */
	{
		Tinfo *ti;

		ti = solidinstance(s);
		if(ti != nil) {
			instance = ti->t;
			if(instance->type != TFUNC)
				diag(name, "%s redeclared as function: %P", s->name, proto);
			else
			if(instance->proto != nil && instance->proto->sym == nil &&
			   instance->proto->left != nil && instance->proto->left->type == OVARARG)
				;	/* pack.c's forward reference, `(...)` */
			else
			if(protocmp(proto, instance->proto))
				diag(name, "function redeclaration: %P to %P",
								proto, instance->proto);
		}
	}

	if(name->left) {
		diag(name, "illegal function declaration");
		return;
	}

	if(context == nil || context->target_info == nil)
		fatal("fundecl: contexto de compilação sem TargetInfo");
	frame = context->target_info->automatic_base;
	params = context->target_info->parameter_base;
	stmp = 0;
	maxframe = 0;

	n = an(OFUNC, args, nil);
	n->sym = name->sym;
	n->t = basic;
	name->left = n;

	t = at(TFUNC, basic);
	t->class = basic->class;
	if(t->class == 0)
		fatal("fundecl %d %P", t->class, proto);

	t->proto = proto;

	/* pushdcl()'s own ONAME case (just above) has the full story on
	 * why the return value, not the internal side-effect alone, is
	 * what every caller needs. */
	n->ti = atinfo(n, t);
	proto->t = t;

	/* push arguments */
	enterblock();
	pushdcl(args, Parameter);
	scopeis(context, Parameter);
	preamble(n);
}

/*
 * `Tysym *t`, not `Tysym t` (this function's own original shape) -
 * real bison/yacc-generated output's own trigger, self-hosting this
 * project's own compiler through itself (Makefile.alef): parl.y's own
 * `%token <ltype> Ttypename` makes every `Ttypename` token's semantic
 * value a full `Tysym` (two pointers, 16 bytes) - `adtfunc($1, $3)`
 * (parl.y's own `adtfunc: Ttypename '.' name`) passed one BY VALUE,
 * the only call in this entire codebase that does (grep confirms it -
 * nothing else here takes a bare `Tysym` parameter). The native
 * backend's own calling convention only marshals register-width
 * (1/2/4/8-byte) scalar arguments today (docall(), native.c) - real
 * small-aggregate-by-value argument passing (SysV's own two-eightbyte
 * classification) is a genuine, well-specified ABI feature this
 * backend doesn't implement anywhere, for anything, yet. Since this
 * one call site is the ONLY thing in the whole self-hosting corpus
 * that would ever need it, passing a pointer instead - ordinary,
 * already-well-supported everywhere - avoids implementing that whole
 * feature for a single, eliminable use, rather than a workaround for
 * `y.tab.c` itself (this function and both its call sites are this
 * project's OWN source, parl.y/decl.c, never generated bison output).
 */
Node*
adtfunc(Tysym *t, Node *name)
{
	Sym *s;
	Type *p;
	char *n;
	int junk;
	char buf[Strsize];

	if(t->t->type != TADT) {
		diag(name, "member function must be part of an adt %T", t->t);
		return nil;
	}
	adtbfun = t->t;

	n = name->sym->name;

	p = walktype(t->t, name, &junk);
	if(p == nil) {
		diag(name, "%s not a member of adt %s", n, t->s->name);
		return nil;
	}
	if(p->type != TFUNC)
		diag(name, "%s not a function member %T", n, p);

	sprint(buf, "%s_%s", t->s->name, n);
	s = lookup(buf);
	if(s == nil)
		s = enter(buf, Tid);

	name->sym = s;
	return p->proto;
}

void
adtchk(Node *adtp, Node *fun)
{
	Node *p;

	if(adtp == nil)
		return;

	p = fun->sym->instance->t->proto;
	if(protocmp(adtp, p))
		diag(fun, "prototype mismatch %P and %P", adtp, p);	
}

/*
 * build a pseudo symbol entry for ... in varargs
 */
/*
 * `switch e !{ ... }`, `typeof v !{ ... }`, `alt !{ ... }`: a guarded
 * caselist - one thread at a time in the whole selection. Rewritten
 * as a guarded block around the plain statement, so the lock is taken
 * before the dispatch jumps to a case (a lock call at the top of the
 * case list itself would be skipped) and released where every `break`
 * lands. isblock: the body is a `block` (switch), not a bare list.
 */
Node*
guardsel(Node *sel, Node **body, int isblock)
{
	Node *b;

	b = *body;
	if(b == nil || b->type != OLBLOCK)
		return sel;
	if(isblock)
		b->type = OBLOCK;
	else
		*body = b->left;
	return an(OLBLOCK, sel, nil);
}

Node*
vargptr(void)
{
	Node *n;

	n = an(ONAME, nil, nil);
	n->sym = malloc(sizeof(Sym));

	n->t = builtype[TVOID];
	n->ti = ati(n->t, Parameter);
	n->sym->name = "...";

	params = align(params, builtype[TINT]);
	n->ti->offset = params;

	n = an(OADDR, n, nil);

	return n;
}

/*
 * Function prototype
 */
void
funproto(Node *name, Node *args)
{
	Type *t, *ti;

	name->left = args;

	t = at(TFUNC, name->t);
	t->proto = name;
	name->t = t;

	if(buildadt)
		return;

	{
		Tinfo *prev;

		prev = solidinstance(name->sym);
		if(prev != nil) {
			ti = prev->t;
			if(ti->type != TFUNC)
				diag(name, "redeclared as prototype %P", name);
			else
			if(protocmp(name, t->proto))
				diag(name, "prototype mismatch: %P to %P",
								name, t->proto);
		}
	}
	/* pushdcl()'s own ONAME case has the full story on why the return
	 * value, not the internal side-effect alone, is what every caller
	 * needs. */
	name->ti = atinfo(name, t);
	c_param_proto_done();
	/* a prototype's regparm is the function's: every call needs it */
	if(Scope == 0 && name->sym != nil && (declctor & (3 * Declregparm))) {
		int rest = declctor & ~(3 * Declregparm), vis = declvis;

		declctor &= 3 * Declregparm;
		declvis = 0;
		declattrname(name->sym->name);
		declctor = rest;
		declvis = vis;
	}
}

/* C's `T (*name(inner-args))(outer-args)`: name is a function taking
 * inner-args and returning a pointer to a function taking outer-args and
 * returning T.  musl's signal.h declares sigset with exactly this shape. */
Node*
nestedfunproto(Type *basic, Sym *sym, Node *ind, Node *innerargs, Node *outerargs)
{
	Node *name, *proto, *f;
	Type *ret;

	name = an(ONAME, nil, nil);
	name->sym = sym;

	proto = an(ONAME, outerargs, nil);
	proto->sym = sym;
	ret = at(TFUNC, basic);
	ret->proto = proto;
	proto->t = ret;

	for(f = ind; f; f = f->left)
		ret = at(TIND, ret);
	name->t = ret;
	funproto(name, innerargs);
	return name;
}

static void
runecvt(const TargetInfo *info, String *s)
{
	int n;
	Rune r;
	char *c, *d;

	c = s->string;
	s->string = malloc(s->len*sizeof(Rune));
	d = s->string;
	while(s->len) {
		n = chartorune(&r, c);
		if(info->little_endian) {
			*d++ = r;
			*d++ = r>>8;
		}
		else {
			*d++ = r>>8;
			*d++ = r;
		}
		s->len -= n;
		c += n;
	}
	s->len = d - s->string;
}

/*
 * Return node for a string constant
 */
/*
 * L"text": the UTF-8 bytes become 4-byte little-endian code points, plus a
 * 4-byte NUL - `wchar_t []` as musl (and every C99 hosted ABI here) has it.
 */
static void
widecvt(const TargetInfo *info, String *s)
{
	int n, k, nchar;
	Rune r;
	char *c, *d;
	long left;

	c = s->string;
	left = s->len - 1;		/* without the terminator */
	nchar = 0;
	for(k = 0; k < left; ) {
		n = chartorune(&r, c + k);
		k += n;
		nchar++;
	}
	d = malloc((nchar+1)*4);
	memset(d, 0, (nchar+1)*4);
	nchar = 0;
	for(k = 0; k < left; ) {
		n = chartorune(&r, c + k);
		k += n;
		if(info->little_endian) {
			d[4*nchar] = r;
			d[4*nchar+1] = r>>8;
			d[4*nchar+2] = r>>16;
			d[4*nchar+3] = r>>24;
		} else {
			d[4*nchar] = r>>24;
			d[4*nchar+1] = r>>16;
			d[4*nchar+2] = r>>8;
			d[4*nchar+3] = r;
		}
		nchar++;
	}
	s->string = d;
	s->len = (nchar+1)*4;
	s->wide = 0;
}

static Node*
strnodebuild(String *s, Type *t)
{
	Node *n;
	static int strno;
	char buf[Strsize];

	sprint(buf, ".s%d", strno++);

	/* Make a node */
	n = an(ONAME, nil, nil);
	n->t = at(TARRAY, t);
	n->t->size = s->len;
	n->t->class = Internal;

	n->sym = enter(buf, 0);
	n->ti = ati(n->t, Internal);

	s->next = strdat;
	s->n = *n;
	strdat = s;

	return n;
}

Node*
strnarrow(String *s)
{
	if(s == nil || s->wide)
		fatal("strnarrow: literal não é estreito");
	return strnodebuild(s, builtype[TCHAR]);
}

Node*
strnode(const CompilationContext *context, String *s, int isrune)
{
	Type *t;
	const TargetInfo *info;

	if(context == nil || context->target_info == nil)
		fatal("strnode: contexto de compilação sem TargetInfo");
	info = context->target_info;
	t = builtype[TCHAR];
	if(isrune) {
		t = builtype[TSUINT];
		runecvt(info, s);
	}
	if(s->wide == 2) {
		t = builtype[TSUINT];		/* C11 u"": char16_t elements */
		runecvt(info, s);
	} else if(s->wide) {
		t = builtype[TINT];		/* wchar_t is a 4-byte int */
		widecvt(info, s);
	}
	return strnodebuild(s, t);
}

/*
 * expandinit() (just above) returns its own synthesized assignment
 * SEQUENCE as an OLIST chain (the "statement list" shape every other
 * caller here - localinit(), scopelocals() - already expects). A
 * compound literal (below) needs the SAME sequence as one ordinary
 * comma-operator EXPRESSION instead (so it can embed the whole thing,
 * side effects included, at the exact point the literal itself
 * appears, rather than splicing statements into a block) - this just
 * re-spells the identical tree shape, OLIST swapped for OCOMMA node
 * by node.
 */
static Node*
listtocomma(Node *n)
{
	if(n == nil)
		return nil;
	if(n->type != OLIST)
		return n;
	return an(OCOMMA, listtocomma(n->left), listtocomma(n->right));
}

/*
 * A real C99 compound literal, `(Type){...}` - parl.y's own castexpr
 * alternative (see its own note there) calls here with `t` (the
 * parsed target type) and `init` (the brace-list content, already
 * wrapped in one top-level OILIST the same way an ordinary `Type name
 * = {...};` declaration's own zinit/zelist always is). vix/'s own
 * real trigger (a large, unmodified real C editor): `return
 * (str8){0};`, `*left = (str8){...};`, `&(KeyAction){.func = f}`
 * inside a static table - all over util.c/view.c/ui-terminal.c/
 * vix-prompt.c/...
 *
 * Real C99 gives a compound literal AUTOMATIC storage duration when
 * it appears inside a function (a fresh copy every time control
 * reaches it) and STATIC duration at file scope. Rather than a THIRD
 * kind of storage this compiler's own type system would need to grow
 * just for this, both branches below reuse an ALREADY-real one:
 * `Scope` (decl.c's own enterblock()/leaveblock() depth counter, 0
 * at file scope, >0 inside any block) picks between them. `curfunc`
 * (fundecl()'s own bookkeeping) looked like the obvious signal here
 * first - "nil at file scope" - but is exactly wrong: it's set once
 * a function is first seen and, confirmed by tracing a real repro,
 * NEVER cleared afterward, so every top-level declaration for the
 * rest of the file (`static const KeyAction *ap = &(KeyAction){...};`
 * right after some earlier `static int myfunc(...) {...}`) would
 * wrongly take the Automatic branch below. `Scope` is what fundecl()
 * itself already checks for the identical "is this genuinely file
 * scope" question (its own `if(Scope != 0 || ...)` guard).
 *
 * Automatic branch (inside a function): synthesizes a real, ordinary
 * local variable (same `pushdcl()`/`atinfo()` registration path any
 * `Type name;` local goes through - Scope is already whatever block
 * this expression is nested in, so it lands in the right one) and
 * reuses expandinit() (just above) - the SAME member-by-member
 * assignment-sequence expander localinit() already relies on for a
 * real `Type name = {...};` local - to turn the initializer into
 * real assignment statements. Those are sequenced, purely for their
 * side effects, via OCOMMA (already a real expression-level node
 * here - forexprlist's own note has the precedent) ending in a fresh
 * reference to the temp itself, so the WHOLE compound literal is one
 * self-contained expression: no block/statement-list surgery needed
 * to splice anything in at the right position, unlike a hoisted
 * declaration would.
 *
 * One real, deliberate simplification against full C99 semantics: a
 * compound literal used more than once (a loop body, a recursive
 * call) still gets exactly ONE stack slot for its own function,
 * reused/overwritten each time, matching how this compiler already
 * treats an ordinary local - not a fresh one per syntactic use the
 * way real automatic storage duration implies. Never observably
 * different for vix's own real uses (every one immediately copies
 * the value out via assignment or folds it into a `static const`
 * table - never keeps the compound literal's OWN address live past
 * the statement it appears in).
 *
 * Global branch (file scope): a compound literal here can only ever
 * hold a real compile-time CONSTANT anyway - the same rule real C
 * itself already imposes on any static initializer - so this mirrors
 * an ordinary `static Type name = {...};` top-level declaration
 * exactly (decllist's own `pushdcl($2, Global); gendata($2);
 * ` action, parl.y), giving the literal real, addressable static
 * storage other static data (`&(KeyAction){...}` inside a bigger
 * `static const KeyBinding` table) can safely take the address of.
 */
/*
 * An imaginary constant `v i` of element type `et`: the compound
 * literal `(_Complex et){0, v}`. `ext` carries a long double's exact
 * extended value (lex.c ldconst()), nil otherwise.
 */
Node*
imagconst(Type *et, double v, void *ext)
{
	Node *re, *im;

	re = an(OCONST, nil, nil);
	re->t = et;
	re->fval = 0;
	im = an(OCONST, nil, nil);
	im->t = et;
	im->fval = v;
	if(ext != nil)
		im->aux = ext;
	return compoundlit(complextype(et), an(OILIST, an(OLIST, re, im), nil));
}

/*
 * K&R parameter declarations (parl.y krdecls): give each declared name
 * its real parameter type (applytype's parameter rules: arrays decay).
 * A `float` parameter arrives as a promoted `double` from unprototyped
 * callers, so it is received as one.
 */
/* parl.y bflist: declare each bitfield/member of one declaration in order. */
Node*
bitfieldlist(Type *type, Node *l)
{
	Node *a, *b;

	if(l == nil)
		return nil;
	if(l->type == OLIST) {
		a = bitfieldlist(type, l->left);
		b = bitfieldlist(type, l->right);
		if(a == nil)
			return b;
		if(b == nil)
			return a;
		return an(OLIST, a, b);
	}
	if(l->left == nil)
		return anonbitfield(type, l->right);
	if(l->right == nil)
		return simpledecl(type, l->left);
	return namedbitfield(type, l->left, l->right);
}

Node*
krtype(Type *t, Node *names)
{
	if(names == nil)
		return nil;
	if(names->type == OLIST) {
		krtype(t, names->left);
		krtype(t, names->right);
		return names;
	}
	applytype(tmcpy(t), names, 1);
	if(names->t != nil && names->t->type == TARRAY) {
		names->t->type = TIND;
		names->t->size = builtype[TIND]->size;
	}
	if(names->t != nil && names->t->type == TSFLOAT)
		names->t = builtype[TFLOAT];
	return names;
}

static Node*
krfind(Node *decls, Sym *s)
{
	Node *r;

	if(decls == nil)
		return nil;
	if(decls->type == OLIST) {
		if((r = krfind(decls->right, s)) != nil)
			return r;
		return krfind(decls->left, s);
	}
	return decls->sym == s ? decls : nil;
}

/* Retype the identifier-list parameters in `args` from `decls`. */
void
krapply(Node *args, Node *decls)
{
	Node *d;

	if(!cmode)
		diag(args, "K&R parameter declarations are C only");
	if(args == nil)
		return;
	if(args->type == OLIST) {
		krapply(args->left, decls);
		krapply(args->right, decls);
		return;
	}
	if(args->type != ONAME || args->sym == nil)
		return;
	d = krfind(decls, args->sym);
	if(d == nil || d->t == nil)
		return;
	args->t = d->t;
	if(args->ti != nil)
		args->ti->t = d->t;
}

/*
 * GNU `case lo ... hi: body` as nested labels `case lo: case lo+1: ...
 * case hi: body`, the shape `case 1: case 2:` already has. Bounds must
 * be integer constants; the span is capped so a typo cannot explode.
 */
Node*
caserange(Node *lo, Node *hi, Node *body)
{
	long a, b, v;
	Node *n, *c;

	if(typechk(lo, 0) || typechk(hi, 0))
		return an(OCASE, lo, body);
	rewrite(lo);
	rewrite(hi);
	if(lo->type != OCONST || hi->type != OCONST ||
	   ((1<<lo->t->type) & MINTEGRAL) == 0 || ((1<<hi->t->type) & MINTEGRAL) == 0) {
		diag(lo, "case range bounds must be integer constants");
		return an(OCASE, lo, body);
	}
	a = lo->ival;
	b = hi->ival;
	if(a > b) {
		diag(lo, "empty case range %ld ... %ld", a, b);
		return body;
	}
	if(b - a >= 65536) {
		diag(lo, "case range %ld ... %ld too large", a, b);
		return an(OCASE, lo, body);
	}
	n = body;
	for(v = b; v >= a; v--) {
		c = con(v);
		c->t = lo->t;
		n = an(OCASE, c, n);
		if(v == a)
			break;
	}
	return n;
}

/*
 * `typeof(e)`: e's type, unevaluated. A plain name keeps its declared
 * type (an array stays an array, not the pointer it would decay to).
 */
/*
 * `__auto_type`: a placeholder base type, replaced per declarator by its
 * initializer's type (already type-checked by ivardecl) in localdecls()/
 * simpledecl(); arrays and functions decay as in GNU C.
 */

Type*
autotypemark(void)
{
	if(autotype == nil)
		autotype = tmcpy(builtype[TLINT]);
	return autotype;
}

Type*
autotypeof(Type *base, Node *var)
{
	Type *t;

	if(base != autotype || autotype == nil)
		return base;
	if(var == nil || var->type != ONAME || var->init == nil) {
		diag(var, "__auto_type needs an initializer");
		return builtype[TINT];
	}
	if(var->init->t == nil && typechk(var->init, 0))
		return builtype[TINT];
	t = var->init->t;
	if(t->type == TARRAY)
		t = at(TIND, t->next);
	else if(t->type == TFUNC)
		t = at(TIND, t);
	t = tmcpy(t);
	t->class = base->class;		/* the declaration's storage class */
	return t;
}

/*
 * A declarator's requested alignment (its own `aligned(N)` attribute, or
 * the declaration's `_Alignas`) goes on a private copy of its type:
 * layoutalign() / align() / the data layout honour Type.alignreq.
 */
int	declalign;
int	declthread;	/* the declaration is _Thread_local / __thread */
int	declvis;
int	declctor;
int	declinline;

/*
 * Per-name visibility attributes of file-scope declarations, newest
 * last: the IR of the unit carries them (lower_unit()); a symbol without
 * one takes -fvisibility=.
 */
static struct {
	char	*name;
	int	vis;	/* 1 + visibility, 0 none */
	int	ctor;	/* Declctor|Decldtor|Declnaked */
} *visattr;
static int nvisattr;

/* The pending declaration attributes (declvis, declctor) belong to the
 * file-scope name just declared. */
void
declattrname(char *name)
{
	if((declvis == 0 && declctor == 0) || Scope != 0)
		return;
	if((nvisattr & 63) == 0)
		visattr = realloc(visattr, (nvisattr + 64) * sizeof visattr[0]);
	visattr[nvisattr].name = name;
	visattr[nvisattr].vis = declvis;
	visattr[nvisattr].ctor = declctor;
	nvisattr++;
}

/*
 * The i-th recorded attribute set, oldest first: its name, visibility
 * (1 + visibility, 0 none) and Declctor|Decldtor|Declnaked bits.  0 past
 * the end.
 */
int
declattr(int i, char **name, int *vis, int *ctor)
{
	if(i < 0 || i >= nvisattr)
		return 0;
	*name = visattr[i].name;
	*vis = visattr[i].vis;
	*ctor = visattr[i].ctor;
	return 1;
}

/* `name` was declared __attribute__((naked)) (any of its declarations) */
int
declisnaked(char *name)
{
	int i;

	for(i = 0; i < nvisattr; i++)
		if((visattr[i].ctor & Declnaked) && strcmp(visattr[i].name, name) == 0)
			return 1;
	return 0;
}

/* the N of `name`'s __attribute__((regparm(N))) (any of its
 * declarations), or 0 */
int
declregparm(char *name)
{
	int i;

	for(i = 0; i < nvisattr; i++)
		if((visattr[i].ctor & (3 * Declregparm)) && strcmp(visattr[i].name, name) == 0)
			return (visattr[i].ctor / Declregparm) & 3;
	return 0;
}

void
applyalign(Node *n)
{
	int a;

	if(n == nil)
		return;
	if(n->type == OLIST) {
		applyalign(n->left);
		applyalign(n->right);
		return;
	}
	if(n->type != ONAME || n->t == nil)
		return;
	declattrname(n->sym->name);
	if(declthread && n->t->type != TFUNC) {
		n->t = tmcpy(n->t);
		n->t->tls = 1;
		if(n->t->class == Automatic)
			diag(n, "'%s': a thread-local variable must be static or extern", n->sym->name);
	}
	a = n->alignreq > declalign ? n->alignreq : declalign;
	if(a <= 0 || a <= (int)layoutalign(n->t))
		return;
	n->t = tmcpy(n->t);
	n->t->alignreq = a;
	if(n->t->class == Automatic && a > 16)
		diag(n, "alignment %d of an automatic variable exceeds the 16-byte stack alignment", a);
}

Type*
typeofexpr(Node *e)
{
	Tinfo *ti;

	if(e->type == ONAME && e->sym != nil && (ti = e->sym->instance) != nil &&
	   ti->t != nil)
		return ti->t;
	if(typechk(e, 0) || e->t == nil)
		return builtype[TINT];
	return e->t;
}

/*
 * GNU labels as values, lowered without taking code addresses: every
 * label whose address is taken gets a number, `&&L` is that number as a
 * void* constant (so `static void *t[] = { &&a, &&b };` is a plain
 * constant table), and `goto *e;` becomes a switch over those numbers,
 * filled in by fillcompgotos() once the whole function is parsed (the
 * labels may be taken after the goto).
 */
enum { Maxaddrlabs = 1024, Maxcompgotos = 256 };
static Sym	*addrlabs[Maxaddrlabs];
static int	naddrlabs;
static Node	*compgotos[Maxcompgotos];
static int	ncompgotos;

Node*
labeladdr(Sym *s)
{
	Node *c;
	int i;

	for(i = 0; i < naddrlabs; i++)
		if(addrlabs[i] == s)
			break;
	if(i == naddrlabs) {
		if(naddrlabs == Maxaddrlabs)
			fatal("too many labels whose address is taken");
		addrlabs[naddrlabs++] = s;
	}
	c = con(i + 1);			/* never a null pointer */
	c->t = at(TIND, builtype[TVOID]);
	return c;
}

Node*
compgoto(Node *e)
{
	Node *n;

	n = an(OSWITCH, an(OCONV, e, nil), nil);
	n->left->t = builtype[TLINT];
	if(ncompgotos == Maxcompgotos)
		fatal("too many computed gotos in one function");
	compgotos[ncompgotos++] = n;
	return n;
}

/* fungen(): give every `goto *e` its case list; reset for the next function */
void
fillcompgotos(void)
{
	Node *body, *c, *g;
	int i, k;

	for(k = 0; k < ncompgotos; k++) {
		body = nil;
		for(i = 0; i < naddrlabs; i++) {
			g = an(OGOTO, nil, nil);
			g->sym = addrlabs[i];
			c = an(OCASE, con(i + 1), g);
			body = body == nil ? c : an(OLIST, body, c);
		}
		compgotos[k]->right = an(OBLOCK, body, nil);
	}
	ncompgotos = 0;
	naddrlabs = 0;
}

Node*
compoundlit(Type *t, Node *init)
{
	static int complitn;
	char buf[Strsize];
	Node *n, *lhs, *field, *asgn;

	sprint(buf, ".cl%d", complitn++);

	n = an(ONAME, nil, nil);
	n->sym = enter(buf, 0);
	n->t = tmcpy(t);

	/*
	 * `(const char*[]){filename, NULL}` - an empty-bracket ARRAY
	 * compound literal (parl.y's own new `typecast: xtname '[' ']'`
	 * alternative, its own note has the full story on why `t` can
	 * arrive here with `->size` still 0) - vix/'s own real trigger,
	 * unmodified (sam.c's own `for (... = ... : (const
	 * char*[]){filename, NULL}; ...)`). Backfilled from the real
	 * element count here, the same `listcount()`/`veccnt` idiom
	 * `applyarray()` (just above) already uses for the identical
	 * "empty brackets, real size only knowable from the initializer"
	 * case on an ORDINARY declaration - genuinely required before
	 * either branch below runs, not just cosmetic: `pushdcl()`'s own
	 * Automatic-class frame reservation (`scopeis()`, this same file)
	 * reads `t->size` directly, and a still-0 size here would reserve
	 * NO real stack space at all for a real, non-empty array about to
	 * be written into member by member - confirmed a real, silent
	 * stack-corruption risk if skipped, not just a wrong `sizeof`.
	 */
	if(n->t->type == TARRAY && n->t->size == 0 && init != nil && init->type == OILIST){
		veccnt = 0;
		listcount(init->left, nil);
		n->t->size = veccnt * n->t->next->size;
	}

	if(Scope != 0) {
		n->t->class = Automatic;
		pushdcl(n, Automatic);

		/*
		 * `typechk(init, 0)` - deliberately with `init->t` left NIL
		 * (never seeded to `n->t`, unlike the global branch's own
		 * note just below) - confirmed live by tracing an ordinary
		 * `Type v = {0};` local through this same compiler: ivardecl's
		 * ("$2->t = $1->t") seed (parl.y) runs BEFORE simpledecl()
		 * ever calls applytype() (decl.c) - $1 (the vardecl) has no
		 * real ->t of its OWN yet at that point, so that seed always
		 * writes nil there too. typechk()'s own OILIST case (type.c),
		 * seeing `n->t == nil`, takes its OWN lenient fallback -
		 * `return typechk(n->left, 0)`, typechecking the raw element
		 * LIST as an ordinary expression chain - INSTEAD of the
		 * strict, whole-shape tasgninit() cross-check a REAL `->t`
		 * would trigger (this file's own `compoundlit()` - the global
		 * branch just below - hit exactly that once, over-eagerly
		 * seeding `init->t` first: a correct, fully-specified literal
		 * typechecked fine, but real C's own everyday short-brace
		 * idiom, `(Type){0}` for a multi-member Type, does NOT
		 * enumerate every member and got rejected as "incomplete
		 * tuple/aggregate assignment" - an ordinary `Type v = {0};`
		 * local never hits that same check at all, so a compound
		 * literal being pickier about the identical syntax would be a
		 * real, confirmed regression, not a stricter correctness
		 * check). This lenient path is still real, necessary work,
		 * not a pure no-op, though: a LEAF that's itself a full
		 * expression rather than a bare reference (`.end = a+1` -
		 * `a`'s own `->t` is already set the moment it's parsed,
		 * straight from its symbol's Tinfo, but OADD's own result
		 * type is only ever computed by a real typecheck walking
		 * over it) reaches expandinit() below with a still-nil `->t`
		 * without this call - confirmed the hard way: `(Filerange)
		 * {.start = a, .end = a+1}` inside a real function failed
		 * "incompatible types: LINT = TZ" purely because this call
		 * was missing, an ordinary `Filerange v = {.start = a, .end =
		 * a+1};` local (typechecked as part of ITS OWN declaration by
		 * ivardecl, unaffected) compiling identically fine right next
		 * to it. `rewrite(init)` alongside it for the same reason
		 * every other real initializer gets it (constant folding,
		 * mainly) - ivardecl's own matching pair of calls.
		 */
		typechk(init, 0);
		rewrite(init);

		field = an(ONAME, nil, nil);
		field->sym = n->sym;
		derivetype(field);

		asgn = expandinit(field, field->t, init);

		lhs = an(ONAME, nil, nil);
		lhs->sym = n->sym;
		derivetype(lhs);

		if(asgn == nil)
			return lhs;
		return an(OCOMMA, listtocomma(asgn), lhs);
	}

	/*
	 * No `typechk(init, 0)` here either, same reasoning as the
	 * automatic branch's own note above, and confirmed the identical
	 * way against an ordinary `static Type g = {0};` GLOBAL: gendata()
	 * -> cemit_global() emits a global's own `{...}` initializer as
	 * REAL C syntax, verbatim (cglobalinit()/cglobalinitlist(),
	 * cemit.c's own note there) - real gcc/clang, compiling the
	 * GENERATED C, is what actually validates/lays out the aggregate,
	 * short-brace-zero-fill included, not this compiler itself.
	 * Forcing an eager tasgninit() pass here first would, again,
	 * reject a short `(Type){0}` an ordinary global's own identical
	 * `{0}` sails through untouched.
	 */
	n->t->class = Internal;
	n->init = init;
	rewrite(init);

	pushdcl(n, Global);
	queuedata(n);

	return n;
}

void
coverset(Node *n)
{
	if(n->left) {
		typechk(n->left, 0);
		rewrite(n->left);

		if(n->left->type != OCONST)
			diag(n, "value must be constant");
		else
			setbase = n->left->ival;
	}
	n->sym->sval = setbase++;
}

void
newtype(Type *tspec, Node *name, Node *farg)
{
	Sym *sym;

	sym = name->sym;

	/*
	 * C's tag and ordinary-identifier namespaces are separate; Alef's
	 * own symbol table has one, unified namespace instead. When the
	 * alias is spelled exactly like the tag it aliases (real C's
	 * `typedef union Value {...} Value;`, lobject.h - parl.y's
	 * ztname's own new with-body alternative, which builds the real
	 * type and already binds it to this exact symbol before ever
	 * calling here - see its own port note), `sym` and `tspec->sym`
	 * (or, for aggr/union/adt, `tspec->tag`) are the SAME symbol,
	 * already correctly bound: nothing left to do, and the
	 * redeclaration check just below would otherwise fire a false
	 * positive (it can only tell "already a real type", not "already
	 * a real type *because this exact statement's own tag just built
	 * it*").
	 *
	 * `tspec->tag == sym`/`tspec->sym == sym` (matching this comment's
	 * own original description), not just `sym->ltype == tspec`
	 * (checking the TWO TYPE OBJECTS are literally the same pointer) -
	 * a real, confirmed gap this session found self-hosting this
	 * project's own compiler through itself (Makefile.alef): real C's
	 * OTHER common shape for this same idiom, a real bison/yacc-
	 * generated trigger, `union YYSTYPE {...};` and
	 * `typedef union YYSTYPE YYSTYPE;` as two SEPARATE statements
	 * (real C's tag and typedef-name namespaces being separate means
	 * this is entirely equivalent to the combined form) - `tspec`
	 * here (resolved fresh for the SECOND statement's own `union
	 * YYSTYPE` type-specifier) doesn't come back as the identical
	 * pointer `sym->ltype` already holds (the first statement's own
	 * type object) even though it names the exact same tag, so the
	 * old pointer-identity check missed exactly the case its own
	 * comment already described.
	 *
	 * Checking `->tag` unconditionally (not just for TAGGREGATE/
	 * TUNION/TADT) is safe now that a tagged `enum` gets one too
	 * (parl.y's own `Tset ztag '{' setlist '}'`/`Tset Ttypename '{'
	 * setlist '}'` rules - `at(TINT, nil)`, a fresh per-tag Type
	 * object, not the one shared, global `builtype[TINT]` singleton
	 * every OTHER plain `int` in the whole program also points at,
	 * which could never safely carry any one tag's own identity):
	 * `builtype[]`'s own entries never have `->tag` set to anything
	 * (typeinit()'s own tyconst[] table only ever fills in
	 * type/size/align), so checking it against a real, non-nil `sym`
	 * is a safe no-op for every other plain scalar typedef.
	 */
	if(tspec && (sym->ltype == tspec || tspec->tag == sym || tspec->sym == sym))
		return;

	if(sym->ltype && sym->ltype->type != TXXX && !typedefhides(sym)) {
		diag(name, "%s redeclared type specifier %T", sym->name, sym->ltype);
		return;
	}

	if(tspec == nil) {
		tspec = at(TXXX, 0);
		tspec->sym = sym;
	}

	if(farg == 0)
		applytype(tspec, name, 0);
	else {
		Node *f;

		if(tspec == nil) {
			diag(name, "function typedef requires return type");
			tspec = builtype[TINT];
		}
		/*
		 * `typedef char *Fn(int, char*);` - a real, unmodified C
		 * function-TYPE typedef (not a function-POINTER one, `typedef
		 * char *(*Fn)(int, char*);` - that shape already worked,
		 * going through applytype()'s own OFUNC/ONAME case, `vardecl`
		 * itself parsing the surrounding parens/`*` as an ordinary
		 * declarator). vix/'s own real, unmodified trigger (vix.h's
		 * own `KEY_ACTION_FN` macro, `#define KEY_ACTION_FN(name)
		 * const char *name(Vix*, const char*, const Arg*)`). `name`
		 * here (`vardecl`'s own return value, parl.y's grammar rule
		 * just above) already carries the declarator's OWN return-
		 * type indirection (`name->right`, the OIND chain from `Fn`'s
		 * own leading `*`) - unlike the `farg==0` branch just above,
		 * which reaches it through applytype()'s ONAME case, THIS
		 * branch used to skip straight to `name->t = tspec;`, silently
		 * dropping that indirection entirely (confirmed the hard way:
		 * `Fn`'s own registered type came back as plain `BYTE`,
		 * never `*BYTE`, corrupting every later use of the typedef -
		 * vix-lua.c's own real `vix_action_new(..., keymapping, ...)`
		 * call, `keymapping` a real `KeyActionFunction`-shaped
		 * function, failing "prototype mismatch" against its own
		 * declared parameter type). Mirrors applytype()'s own
		 * identical loop (its ONAME case, type3.c) - the one thing
		 * that branch does that this one has to reproduce by hand,
		 * since `funproto()` (just below) only ever attaches the
		 * parameter list, never touches the return type's own
		 * indirection at all.
		 */
		for(f = name->right; f; f = f->left)
			tspec = at(TIND, tspec);
		name->t = tspec;
		/* funproto() also declares `sym` as an object of the function
		 * type; a typedef only names the type, so restore the previous
		 * instance or the C lexer would read later uses as identifiers. */
		{
			Tinfo *inst = sym->instance;

			funproto(name, farg);
			sym->instance = inst;
		}
	}

	sym->lexval = Ttypename;
	sym->ltype = name->t;
	if(cmode)
		c_bind_typedef(sym, name->t);

	/*
	 * A function-POINTER typedef's parameter list (`typedef int
	 * (*lua_CFunction)(lua_State *L);`, real unmodified lua.h) parses
	 * its named parameters through the SAME `c_param_bind()` any real
	 * function declarator uses (applytype()'s own OFUNC/ONAME case,
	 * this function's own farg==0 branch above) - opening one csymtab
	 * scope for the whole parameter list, same as c_param_bind()'s own
	 * header comment describes. A real function declaration always
	 * closes that scope itself (fundecl()'s enterblock() adopts it;
	 * funproto()'s own c_param_proto_done() call, reached above when
	 * farg!=0, drops it) - but a typedef is neither: nothing else in
	 * this function's own control flow ever reaches either closing
	 * path for a plain function-POINTER shape, so the scope - and the
	 * `paramscope` flag marking it still open - leaked forward, stuck
	 * open for the REST of the translation unit. A real, confirmed
	 * bug: the SAME global `paramscope` flag makes the NEXT unrelated
	 * prototype's OWN funproto()->c_param_proto_done() call believe
	 * ITS OWN (nonexistent, e.g. `extern int f(void);`) parameter
	 * scope needs closing, so it closes THIS leaked one instead -
	 * unbinding whatever got registered at that scope depth in
	 * between (a struct tag forward-declared by an intervening
	 * `typedef struct S S;`, lua.h's own `lua_Debug`) and leaving
	 * every USE of that typedef permanently unresolved (`ar->i_ci`
	 * failing type-checking as "incompatible type: UNRESOLVED.i_ci"
	 * even after `struct lua_Debug {...}` completes it for real,
	 * because buildtype() patches a DIFFERENT, freshly re-entertag()'d
	 * Sym once the tag's own csymtab registration was wrongly
	 * unlinked). Closing it here, unconditionally, is a safe no-op
	 * when nothing is open (c_param_proto_done()'s own `!paramscope`
	 * guard) and otherwise balances exactly the scope this function's
	 * own farg==0/applytype() path can leave dangling.
	 */
	c_param_proto_done();
}

/*
 * GNU extended asm (see struct Asm, parl.h). asmop()/asmclob() wrap
 * one operand / clobber string; asmstmt() flattens the three lists
 * (`args` is nil for a bare `__asm__("...")`, else an OASM node with
 * left = outputs, right = inputs, vlval = clobbers) into the Asm
 * record and hangs every operand expression under one OLIST so the
 * ordinary typechk()/rewrite() walks reach them.
 */
static char*
asmstrdup(String *s)
{
	char *p;
	int n;

	p = malloc(s->len + 1);
	memmove(p, s->string, s->len);
	p[s->len] = 0;
	n = strlen(p);
	(void)n;
	return p;
}

Node*
asmop(String *c, Node *e, Sym *name)
{
	Node *n;
	Asmop *o;

	n = an(OASMOP, e, nil);
	o = malloc(sizeof(Asmop));
	o->constraint = asmstrdup(c);
	o->name = name ? name->name : nil;
	n->aux = o;
	return n;
}

Node*
asmclob(String *s)
{
	Node *n;

	n = an(OASMOP, nil, nil);
	n->aux = asmstrdup(s);
	return n;
}

static void
asmcollect(Node *l, Asm *a, int kind)	/* kind: 0 output, 1 input, 2 clobber */
{
	if(l == nil)
		return;
	if(l->type == OLIST) {
		asmcollect(l->left, a, kind);
		asmcollect(l->right, a, kind);
		return;
	}
	if(kind == 2) {
		if(a->nclob >= 32)
			diag(l, "too many asm clobbers");
		else
			a->clob[a->nclob++] = l->aux;
		return;
	}
	if(a->nout + a->nin >= 32) {
		diag(l, "too many asm operands");
		return;
	}
	if(kind == 0)
		a->op[a->nout++] = l;
	else
		a->op[a->nout + a->nin++] = l;
}

Node*
asmstmt(String *tmpl, Node *args)
{
	Asm *a;
	Node *n, *all;
	int i;

	a = malloc(sizeof(Asm));
	memset(a, 0, sizeof(Asm));
	a->tmpl = asmstrdup(tmpl);
	a->isvolatile = 1;
	a->isbasic = args == nil;
	if(args != nil) {
		asmcollect(args->left, a, 0);
		asmcollect(args->right, a, 1);
		asmcollect(args->vlval, a, 2);
	}
	all = nil;
	for(i = 0; i < a->nout + a->nin; i++)
		all = all == nil ? a->op[i] : an(OLIST, all, a->op[i]);
	n = an(OASM, all, nil);
	n->aux = a;
	return n;
}

/* Pins the variable(s) just declared to the register named by a pending
 * `__asm__("reg")` label (lex.c yylex), if any. */
void
applyasmreg(Node *n)
{
	if(gnureg[0] == 0 || n == nil)
		return;
	if(n->type == ONAME) {
		if(n->ti != nil) {
			n->ti->asmreg = strdup(gnureg);
			gnureg[0] = 0;
		}
		return;
	}
	applyasmreg(n->left);
	applyasmreg(n->right);
}

/*
 * A C99 designator chain `.a.b[2].c` (dchain: OLIST spine of ONAME/OINDEX
 * components, left to right) plus its value, as the nested initializer
 * lists the single-component forms already are: `.a = { .b = { [2] = {
 * .c = value } } }`.
 */
static void
desigflat(Node *c, Node **v, int *n)
{
	if(c->type == OLIST) {
		desigflat(c->left, v, n);
		desigflat(c->right, v, n);
		return;
	}
	if(*n < 32)
		v[(*n)++] = c;
}

Node*
desig(Node *chain, Node *value)
{
	Node *c[32], *node;
	int n, k;

	n = 0;
	desigflat(chain, c, &n);
	node = value;
	for(k = n-1; k >= 0; k--) {
		if(c[k]->type == ONAME) {
			node = an(OINDEX, node, nil);
			node->sym = c[k]->sym;
		} else
			node = an(OINDEX, c[k]->left, node);
		if(k > 0)
			node = an(OILIST, node, nil);
	}
	return node;
}

/*
 * `{ .a.x = 1, .b.y = 2, .a.z = 3 }` reaches typechk() as three separate
 * `.a = {...}` / `.b = {...}` / `.a = {...}` designators (desig()); C means
 * ONE `a` holding x and z. mergedesig() folds later same-named field
 * designators whose value is itself a list into the first, recursively -
 * without it the second `.a = {.z}` re-initializes (zeroes) what `.a = {.x}`
 * already set. Returns the list to use in place of `l` (an OLIST spine).
 */
static void
mergeflat(Node *l, Node **v, int *n)
{
	Node *p, **work;
	int nw, cap;

	if(l == nil)
		return;
	cap = 64;
	nw = 0;
	work = malloc(cap * sizeof(Node*));
	work[nw++] = l;
	while(nw > 0 && *n < 512) {
		p = work[--nw];
		if(p == nil)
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
		v[(*n)++] = p;
	}
	free(work);
}

Node*
mergedesig(Node *l)
{
	Node *v[512], *out;
	int n, i, j, k, changed;

	if(l == nil)
		return l;
	n = 0;
	mergeflat(l, v, &n);
	changed = 0;
	for(i = 0; i < n; i++) {
		if(v[i] == nil || v[i]->type != OINDEX || v[i]->sym == nil ||
		   v[i]->left == nil || v[i]->left->type != OILIST)
			continue;
		for(j = 0; j < i; j++) {
			if(v[j] == nil || v[j]->type != OINDEX || v[j]->sym != v[i]->sym ||
			   v[j]->left == nil || v[j]->left->type != OILIST)
				continue;
			v[j]->left->left = an(OLIST, v[j]->left->left, v[i]->left->left);
			v[j]->left->left = mergedesig(v[j]->left->left);
			v[i] = nil;
			changed = 1;
			break;
		}
	}
	if(!changed)
		return l;
	out = nil;
	for(k = 0; k < n; k++)
		if(v[k] != nil)
			out = out == nil ? v[k] : an(OLIST, out, v[k]);
	return out;
}
