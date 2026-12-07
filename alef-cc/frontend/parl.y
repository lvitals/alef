/*
 * Ported from Plan9-Archive/alef sys/src/alef/port/parl.y: the
 * grammar, essentially unchanged (see implementation porting
 * notes) - `bison -y` accepts Plan9 yacc grammars almost as-is; the
 * differences that mattered are noted inline below, at the exact
 * rule they affect.
 */
%{
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "parl.h"
#define Extern extern
#include "globl.h"
%}

%parse-param {const CompilationContext *context}

/*
 * A token's value carries its source position (srcline, srccol: lex.c),
 * so the lexer's own pushback of looked-ahead tokens keeps it; yylex()
 * hands it to the parser as the token's location.  Each reduction points
 * srcposline/srcposcol at the rule's first token - its operator in
 * `expr '+' expr`, `-expr`, `term '[' expr ']'` - for the nodes its
 * action makes (an(), misc.c): -fsanitize= reports name that column.
 */
%code requires {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"	/* the unnamed union */
struct YYSTYPE
{
	union {
		Node	*node;
		Sym	*sym;
		Type	*type;
		ulong	ival;
		double	fval;
		int	clas;
		String	*string;
		Tysym	ltype;
	};
	long	srcline;
	int	srccol;
};
#pragma GCC diagnostic pop
}

/* Locations: first_line the AST line, first_column the column, last_line
 * 1 for a token's own location (not a rule's). */

%{
#define YYLLOC_DEFAULT(Cur, Rhs, N)	do {				\
	int k_;								\
									\
	(Cur) = (N) ? YYRHSLOC(Rhs, 1) : YYRHSLOC(Rhs, 0);		\
	(Cur).last_line = 0;						\
	srcposline = (Cur).first_line;					\
	srcposcol = (Cur).first_column;					\
	for(k_ = 1; k_ <= (N); k_++)					\
		if(YYRHSLOC(Rhs, k_).last_line) {			\
			srcposline = YYRHSLOC(Rhs, k_).first_line;	\
			srcposcol = YYRHSLOC(Rhs, k_).first_column;	\
			break;						\
		}							\
} while(0)
%}

%define api.value.type {struct YYSTYPE}
%locations

%type <node> zinit ivardecl zelist prog decllist decl vardecllist vardecl ztag
%type <node> localvarlist localvar
%type <node> arglist arrayspec indsp block slist stmnt zexpr zfexpr forexprlist typedeflist
%type <node> term zarlist elist typespec memberlist name krdecls krnames bflist
%type <node> arg bufdim clist case rbody zlab sname adtfunc nlstmnt
%type <node> cbody expr castexpr monexpr setlist zargs
%type <node> selstmnt selslist genlist genassoc offdes
%type <node> telist tcomp ztelist tuplearg ctlist tcase tbody
%type <node> zpolytype polytype info protolist arrayspec1 dchain asmargs aoplist aop aclobs

%type <type> typecast xtname tname tlist ztname variant arrcasttype
%type <clas> sclass
%type <ival> zconst numspec sizeofkw
%type <sym>  stag

/*
 * Two shift/reduce conflicts, both pre-existing in the original
 * grammar (not introduced by this port) and both resolved correctly
 * by yacc/bison's default shift, same as the original Plan9 yacc:
 *  - the classic dangling-else (Tif '(' expr ')' stmnt • Telse stmnt:
 *    shifting binds the else to the nearest unmatched if, which is
 *    the only sensible reading);
 *  - the '.' Ttypename '.' stag ADT-static-field syntax (term '.'
 *    stag vs. a fresh '.' Ttypename '.' stag term) - shifting again
 *    picks the only construct that actually parses further;
 *  - `do stmt while(e)` followed by `;`: shifting makes the `;` part
 *    of the do-while (C's own form) instead of an empty statement,
 *    which is what lets `if(c) do{...}while(0); else` parse.
 *  - a parameter `int (g` followed by `)`: shifting reads `(g)` as a
 *    parenthesized parameter name (`int (g)(int)`, a function-typed
 *    parameter - C's reading for an ordinary identifier) rather than
 *    an obsolete K&R identifier list of an unnamed function type.
 * %expect turns the otherwise-silent "N shift/reduce conflicts"
 * warning into a hard build error if this count ever changes, so a
 * future grammar edit that introduces a new, unreviewed ambiguity
 * gets caught instead of silently resolved by default.
 */
%expect 4

/* numspec's own reduce-vs-Tcqual choice only (see numspec below) */
%nonassoc	Tnumspec
%nonassoc	Tcqual
%left	';'
%left	','
%right	'=' Tvasgn Taddeq Tsubeq Tmuleq Tdiveq Tmodeq Trsheq Tlsheq Tandeq Toreq Txoreq 
%right	'?'
%left	Toror
%left	Tandand
%left	'|'
%left	'^'
%left	'&'
%left	Teq Tneq
%left	'<' '>' Tleq Tgeq
%right	Titer
%left	Tlsh Trsh
%left	'+' '-'
%left	'*' '/' '%'
%right	Tdec Tinc Tcomm Tindir '.' '[' '('

%token <ltype>	Ttypename
%token <sym>	Tid
%token <ival>	Tconst
%token <ival>	Tsname
%token <fval>	Tfconst Tsfconst Tlfconst Tifconst Tsifconst Tlifconst
%token <string>	Tstring
%token <string>	Tasmblock	/* `__asm ... __endasm;`: lex.c asmblock() */

%token Tlint Tluint Tint Tuint Tsint Tsuint Tuchar Tchar Tbool Tfloat Tchannel Tvoid Tcase Tcheck
%token Tbreak Taggregate Tunion Treturn Tswitch Twhile Tfor Tpar Telse 
%token Tandand Tdo Tcomm Toror Tneq Teq Tadt Ttask Tprocess Tselect Tif Traise
%token Tleq Tgeq Tindir Tlsh Trsh Tset Trescue Tintern Textern Tdefault
%token Taddeq Tsubeq Tmuleq Tdiveq Tmodeq Trsheq Tlsheq Tcontinue Tnewtype
%token Tandeq Toreq Txoreq Tgoto Tdec Tinc Tnil Talloc Tunalloc
%token Tguard Tprivate Ttuple Tbecome Titer Tzerox Tvasgn Ttypeof Tcsnd
/*
 * C compatibility (see sclass's and xtname's own port notes below,
 * and the current implementation's "C: compatibilidade" section): Tcqual covers the
 * three qualifiers (`const`/`volatile`/`register`/`static`) this
 * port accepts but gives no separate meaning to; Tcunsigned/
 * Tcsigned/Tcshort/Tclong are the composable C integer-width/
 * signedness keywords Alef itself never had (it only ever had
 * already-fused names - `uint`, `sint`, ...).
 */
%token <ival> Tcqual
%token Tcunsigned Tcsigned Tcshort Tclong Tcomplex Trealpart Timagpart Tellipsis Ttypeofx Tautotype Talignas Tsexpr Tthread
%token Tstorage Talignof
%token Tvastart Tvaarg Tvaend Tvacopy Tgeneric Toffsetof Tstaticassert
/*
 * `lex.c`'s own note (the `t2 == '['` branch, yylex()) has the full
 * story: a `[` that lexer feedback has already confirmed is followed
 * by a raw constant (`Tconst`), disambiguated from `xtname`'s own
 * `Ttypename '[' variant ']'` alternative - a real LALR(1) ambiguity,
 * not a stylistic choice. Never produced by rawlex() directly, only
 * by this reclassification.
 */
%token Tarraylb
/*
 * Same story as `Tarraylb` just above, for the completely EMPTY
 * bracket pair instead (`gid_t []`) - `arg`'s own `xtname Tarrayelb`
 * alternative's note has the details on why a SEPARATE token from
 * `Tarraylb` (not reused) is right here.
 */
%token Tarrayelb
/*
 * `lex.c`'s own keyword-table entry for `__builtin_va_list` has the
 * full story - `xtname`'s own matching alternative, below, is the
 * only grammar surface this needs.
 */
%token Tbuiltinvalist Tgnutypeof Tasm Tsfloat Tdot2

%%
prog:		decllist
		{
			packdepend(context);
			strop();
		}
		;

decllist	:
		{ $$ = nil; }
		| decllist decl
		{
			/*
			 * Belt-and-suspenders close of `tname`'s own
			 * `curdecltype`-setting side effect (its own note there
			 * has the full story): every `decl` alternative that
			 * itself reads `curdecltype` already resets it right in
			 * its own final action, but the ones that DON'T (a
			 * function definition, an ADT method, a prototype-only
			 * decl) leave whatever `tname` just set sitting there -
			 * harmless UNLESS the very next top-level `decl` happens
			 * to be the ONE alternative that never sets `curdecltype`
			 * itself either (`sclass typespec vardecllist ';'`, the
			 * anonymous-aggr/enum-with-trailing-name case) - resetting
			 * here, right after every top-level `decl` reduces
			 * regardless of which alternative it was, closes that
			 * window unconditionally.
			 */
			curdecltype = nil;
			$$ = an(OLIST, $1, $2);
			pushdcl($2, Global);
			globinit($2);
			gendata(context, $2);
		}
		;

decl		: ';'
		{
			/* Empty declaration: a macro that expands to nothing
			 * leaves a lone `;`. */
			$$ = nil;
		}
		| tname vardecllist ';'
		{
			curdecltype = nil;
			$$ = simpledecl($1, $2);
		}
		/* GNU basic asm at file scope: `__asm__("...");` */
		| Tasm asmquals '(' Tstring ')' ';'
		{
			gentoplevelasm(context, $4);
			$$ = nil;
		}
		/* the same as a block: `__asm ... __endasm;` */
		| Tasmblock
		{
			gentoplevelasm(context, $1);
			$$ = nil;
		}
		/* C11 `_Static_assert(constant, "message");` - a declaration that only checks. */
		| Tstaticassert '(' expr ',' Tstring ')' ';'
		{
			staticassert($3, $5);
			$$ = nil;
		}
		| Tstaticassert '(' expr ')' ';'
		{
			staticassert($3, nil);
			$$ = nil;
		}
		/*
		 * `int :8*(sizeof(time_t)-sizeof(long))*(__BYTE_ORDER==
		 * 4321);` - a real ANONYMOUS bitfield (no declarator at all,
		 * just a width) - musl's own real <bits/alltypes.h>, `struct
		 * timespec`'s own padding between `tv_sec`/`tv_nsec` (real
		 * trigger for `<sys/types.h>`/`<sys/stat.h>`/`<poll.h>`/
		 * `<signal.h>`/`<time.h>`, every one of them pulling this
		 * same header in). "Bitfields" was already catalogued as a
		 * whole missing feature (the current implementation's own C99-compat table,
		 * `int x:4;`) - this is deliberately only the ANONYMOUS
		 * slice of it, the one real trigger found: never a problem to
		 * leave unread (there's no name to read it BY), so
		 * `anonbitfield()` (decl.c) only ever needs to compute how
		 * many bytes of pure padding it contributes to the struct's
		 * own layout. Real per-bit storage (read/write with masking,
		 * both backends) for a NAMED bitfield is a substantially
		 * bigger, separate feature, with no real trigger yet - left
		 * as a plain syntax error on purpose (`vardecl` has no `Tid
		 * ':' expr` alternative at all), not guessed at speculatively.
		 */
		| tname ':' expr ';'
		{
			$$ = anonbitfield($1, $3);
		}
		/*
		 * `int _flags2:24;` - a real NAMED bitfield (glibc's own
		 * `struct _IO_FILE` in this glibc version - `_flags2` used to
		 * be a plain `int`, no `:24`, in older glibc). Same "real
		 * per-bit storage not implemented" limitation the anonymous
		 * form's own note (just above) already documents -
		 * `namedbitfield()` (decl.c) only gives the name enough real
		 * storage to keep the struct's own layout correct past this
		 * point, same scope as the anonymous case, just keeping the
		 * declarator's name instead of discarding it.
		 */
		| tname bflist ';'
		{
			$$ = bitfieldlist($1, $2);
		}
		| tname vardecl '(' arglist ')' krdecls
		{
			if($6 != nil)
				krapply($4, $6);
			fundecl(context, $1, $2, $4);
		}
		block
		{
			fungen(context, $8, $2);
			$$ = $2->left;
		}
		| tname adtfunc '(' arglist ')'
		{
			if($1->class != External && $1->class != Global)
				diag($2, "%s illegal storage class for adt function",
						sclass[$1->class]);
			fundecl(context, $1, $2, $4);
			adtchk($2->init, $2);
			$4->init = nil;
		}
		block
		{
			fungen(context, $7, $2);
			adtbfun = nil;
			$$ = $2->left;
		}
		| tname vardecl '(' arglist ')' ';'
		{
			applytype($1, $2, 0);
			funproto($2, $4);
			$$ = $2;
		}
		/* `raise` is also a C function name. */
		| tname Traise '(' arglist ')'
		{
			Node *name;

			name = an(ONAME, nil, nil);
			name->sym = enter("raise", 0);
			fundecl(context, $1, name, $4);
			$<node>$ = name;
		}
		block
		{
			fungen(context, $7, $<node>6);
			$$ = $<node>6->left;
		}
		/* `raise` is an Alef statement keyword but also an ISO C library
		 * function.  Accept it in the unambiguous function-name position
		 * used by musl's `int raise(int);` declaration. */
		/*
		 * `static double pzero(double), qzero(double);` and `long
		 * f(), g();` - several function declarators sharing one base
		 * type (real C; musl's src/math/j0.c, src/internal/dynlink.h).
		 * Each further declarator arrives as an OLIST(name, arglist)
		 * pair from `protolist`, and the shared base type is applied
		 * to every one exactly as vardecllist does for plain
		 * variables.
		 */
		| tname vardecl '(' arglist ')' ',' protolist ';'
		{
			Node *l;

			applytype($1, $2, 0);
			funproto($2, $4);
			$$ = $2;
			for(l = $7; l != nil; l = l->right) {
				applytype($1, l->left->left, 0);
				funproto(l->left->left, l->left->right);
				$$ = an(OLIST, $$, l->left->left);
			}
		}
		| tname Traise '(' arglist ')' ';'
		{
			Node *name;

			name = an(ONAME, nil, nil);
			name->sym = enter("raise", 0);
			applytype($1, name, 0);
			funproto(name, $4);
			$$ = name;
		}
		/* Function returning a pointer to another function.  musl's
		 * signal.h uses this exact declarator for sigset. */
		/*
		 * A function DEFINITION returning a pointer to function:
		 * `void (*signal(int sig, void (*handler)(int)))(int) { ... }`
		 * (musl's signal(), sigset(), raise-family). The return type is
		 * the pointer-to-function built from the outer parameter list;
		 * fundecl()/fungen() then work exactly as for any other function.
		 */
		| tname '(' indsp Tid '(' arglist ')' ')' '(' arglist ')'
		{
			Type *ft;
			Node *name;

			ft = at(TFUNC, $1);
			ft->proto = an(OPROTO, $10, nil);
			name = an(ONAME, nil, nil);
			name->sym = $4;
			fundecl(context, mkcast(ft, $3), name, $6);
			$<node>$ = name;
		}
		block
		{
			fungen(context, $13, $<node>12);
			$$ = $<node>12->left;
		}
		| tname '(' indsp Tid '(' arglist ')' ')' '(' arglist ')' ';'
		{
			$$ = nestedfunproto($1, $4, $3, $6, $10);
		}
		| sclass Tgnutypeof '(' Tid ')' Tid ';'
		{
			$$ = aliasdecl($1, $4, $6);
		}
		| sclass typespec
		{
			/*
			 * Known type before vardecllist, like the local sibling
			 * (nlstmnt's `sclass typespec`): a later declarator's
			 * initializer may name an earlier one - zlib-style
			 * `struct S {...} st, *sp = &st;` failed "undefined
			 * variable st" and then crashed the compiler.
			 */
			if($2) {
				buildtype($2);
				if($2->type == OSETDECL)
					$2->t = at(TINT, nil);
				if($2->t)
					curdecltype = $2->t;
			}
		}
		vardecllist ';'
		{
			curdecltype = nil;
			/*
			 * vardecllist, not a bare ';' (verbatim original had
			 * just `typespec ';'` here - see the sibling
			 * Tnewtype rules just below for why $$ is explicitly
			 * nil'd rather than left as bison's default $$=$1,
			 * still true here): real C's `union { ... } name;`/
			 * `struct { ... } p1, p2;` - an anonymous (or tagged)
			 * aggr/union given a member/variable NAME right
			 * after its own body (lobject.h's own TString:
			 * `union { size_t lnglen; TString *hnext; } u;`) -
			 * needs the declared type to flow into a declarator
			 * list, exactly like any other member type (`int
			 * x;`'s own `tname vardecllist ';'` alternative,
			 * above). vardecllist's own empty alternative still
			 * covers the plain `aggr Foo {...};`/`adt Foo
			 * {...};` case (every sample in samples/ has one) via
			 * simpledecl()'s own nil-vars handling - a SEPARATE
			 * bare-`;'` rule alongside this one would just be
			 * reducible two different, genuinely ambiguous ways
			 * for that exact input (tried, reverted: a real
			 * shift/reduce conflict on ';'). Only reachable
			 * without a DIFFERENT ambiguity now that
			 * Taggregate/Tunion/Tadt's own trailing `ztag` is
			 * gone (armtag()'s own port note in lex.c has the
			 * full story) - Tset (the only typespec shape still
			 * keeping one) never produces a lookahead this
			 * rule's own vardecllist could start consuming
			 * unambiguously the same way, so this stays a clean
			 * addition rather than reopening that conflict.
			 *
			 * `sclass` (not bare `typespec` - lparser.c's own real
			 * trigger, `static const struct { ... } priority[] =
			 * {...};`, an anonymous struct given a storage-class/
			 * qualifier PREFIX) mirrors `tname`'s own `sclass xtname`
			 * shape - `$2->t->class = $1;`, same as that rule's own
			 * `$2->class = $1;`. A SEPARATE bare `typespec vardecllist
			 * ';'` alternative alongside this one (this session's own
			 * first attempt at this fix) is genuinely ambiguous:
			 * `sclass` reduces from EMPTY, so a bare `Taggregate`/
			 * `Tunion` lookahead can't tell "reduce sclass→ε, start
			 * THIS rule" from "shift Taggregate directly, start the
			 * bare one" - confirmed via yacc's own `-Wcounterexamples`
			 * (32 real shift/reduce conflicts). `sclass` itself
			 * already correctly covers the no-qualifier-at-all case
			 * (its own empty base rule) - no separate bare alternative
			 * is needed OR safe here. The one other thing this needed:
			 * `decl`'s own opaque-forward-declaration alternatives,
			 * just below, ALSO go through `sclass` now (`sclass
			 * Taggregate Tid ';'`) instead of starting bare with
			 * Taggregate/Tunion themselves - real C harmlessly allows
			 * (and ignores) a storage-class prefix there too (`static
			 * struct Foo;`) - with every Taggregate/Tunion-starting
			 * `decl` alternative uniformly behind one shared `sclass`
			 * reduction, the only remaining decision point is
			 * "Taggregate/Tunion vs one of `xtname`'s own tokens",
			 * already disjoint and conflict-free (`tname`'s own
			 * `sclass xtname`).
			 *
			 * $2 can still be nil here (Tadt with no tag - its own
			 * diag() already fired). $2->t can ALSO still be nil even
			 * when $2 itself isn't: buildtype() deliberately returns
			 * immediately, without ever touching ->t, for a real
			 * OSETDECL (Tset/`enum` - its own real leading `if(n->type
			 * == OSETDECL) return;`, type3.c) - a bare `enum {...};`
			 * declares a group of individually-typed CONSTANTS, not
			 * one shared aggregate Type a storage class could even
			 * mean anything on. A real, separate null-pointer crash
			 * this session found testing this exact grammar change
			 * against real Alef source (libalef/std/rand.l's own `enum {
			 * LEN = 607, ... };`) - `$2->t->class = $1` unconditionally
			 * (this rule's own first version) segfaulted the compiler
			 * itself dereferencing that nil `->t`.
			 */
			if($2) {
				if($2->t) {
					$2->t = withqual($2->t, ($1 >> QInClass) & Qmask);
					$2->t->class = $1 & 0xff;
				} else
					/*
					 * `enum { ... } name;` - vix/'s own real
					 * trigger (a large, unmodified real C editor,
					 * via a real system header its own `lua.h`/
					 * `lauxlib.h` pull in): the sibling `$2->t->
					 * class = $1` guard just above this (this
					 * rule's own note, above) already knows
					 * `$2->t` can be nil here - a bare anonymous
					 * `enum {...}` (OSETDECL) genuinely has no
					 * single shared aggregate Type, by design
					 * (buildtype()'s own early return) - but this
					 * call was still reached UNCONDITIONALLY right
					 * after it, `simpledecl()` -> `applytype()`
					 * dereferencing that same nil pointer a few
					 * lines later (`tbasic->class`) with no guard
					 * at all - a real, confirmed null-pointer
					 * crash (vix's own real trigger: an anonymous
					 * `enum {...}` immediately followed by a
					 * trailing variable name, e.g. `type`).  Real
					 * C gives a plain `enum`'s own underlying
					 * representation as `int` - `at(TINT, 0)`
					 * (type3.c's own "unknown type" fallback uses
					 * the identical idiom) is exactly that,
					 * letting `$3`'s own named variable(s) end up
					 * correctly `int`-typed instead of crashing or
					 * silently vanishing.
					 */
					$2->t = at(TINT, 0);
				$$ = simpledecl($2->t, $4);
			} else
				$$ = nil;
		}
		| Tnewtype ztname
		{
			/*
			 * `typedef unsigned short u_short, ushort;` - real C's
			 * multi-name typedef (musl's own real <sys/types.h>,
			 * several of these: `u_short`/`ushort`, `u_int`/`uint`,
			 * `u_long`/`ulong`) - this rule used to accept only ONE
			 * `vardecl` outright, no comma list at all (confirmed
			 * with the simplest possible repro, `typedef int a, b;`
			 * - fails the identical way even with a plain, single-
			 * keyword base type, nothing musl-specific about the
			 * gap itself). `curtypedef` (`globl.h`'s own note has the
			 * full story on why a SEPARATE global from `curdecltype`)
			 * carries `ztname`'s own value across the whole list -
			 * `typedeflist` (below) reads it once per comma-separated
			 * declarator, calling `newtype()` for each exactly the
			 * way this rule's own single-declarator form always did.
			 */
			curtypedef = $2;
			if(typedefqual != 0)	/* `typedef const struct {...}`, lex.c */
				curtypedef = withqual($2, typedefqual);
			typedefqual = 0;
		}
		typedeflist ';'
		{
			curtypedef = nil;
			$$ = nil;
		}
		| Tnewtype Tid ';'
		{
			$2->lexval = Ttypename;
			$2->ltype = at(TPOLY, nil);
			$2->ltype->sym = $2;
			$$ = nil;
		}
		/*
		 * C's opaque/incomplete struct - `struct Tag;` alone, no
		 * body, ever (real C's way of hiding an implementation:
		 * usable only through a pointer - `Tag*` is always a fixed,
		 * known size regardless of what Tag itself is - never as a
		 * complete value). `abt(TXXX)`, not a real TAGGREGATE/TUNION:
		 * matches newtype()'s own "not yet resolved" placeholder
		 * exactly (see buildtype()'s own redeclaration check, which
		 * already exempts TXXX for precisely this reason - completing
		 * it later with a real `struct Tag { members };`, in a
		 * translation unit that needs the real layout, is not a
		 * "redeclaration"). Hit compiling real C source through this
		 * port for the first time (lua.h's `typedef struct lua_State
		 * lua_State;`) - see the current implementation's "C: compatibilidade"
		 * section.
		 */
		| sclass Taggregate Tid ';'
		{
			/*
			 * `sclass`, not bare `Taggregate` (this file's own
			 * `sclass typespec vardecllist ';'` note, above, has the
			 * full story - every Taggregate/Tunion-starting `decl`
			 * alternative needs to go through the SAME shared
			 * `sclass` reduction uniformly, or `sclass typespec`
			 * itself becomes ambiguous with whichever ones didn't).
			 * Real C harmlessly allows (and ignores, same as every
			 * other `sclass` use in this grammar) a storage-class
			 * prefix here too - `static struct Foo;` - unusual but
			 * not incorrect.
			 */
			$3 = c_tag_scope_def($3);
			$3->lexval = Ttypename;
			$3->ltype = abt(TXXX);
			$3->ltype->sym = $3;
			$$ = nil;
		}
		| sclass Tunion Tid ';'
		{
			$3 = c_tag_scope_def($3);
			$3->lexval = Ttypename;
			$3->ltype = abt(TXXX);
			$3->ltype->sym = $3;
			$$ = nil;
		}
		;

zargs		:
		{ $$ = nil; }
		| '(' arglist ')'
		{ $$ = $2; }
		;

/*
 * `decl`'s own `Tnewtype ztname { curtypedef = $2; } typedeflist ';'`
 * note has the full story. `$$` is never read by that rule's own
 * final action (`newtype()` already did every declarator's real
 * work, one at a time, as each item here reduced) - kept `<node>`
 * only because every nonterminal needs SOME declared type in this
 * grammar's own union-based `YYSTYPE`, unused otherwise, same as
 * `vardecllist`'s own empty-alternative `$$ = nil`.
 */
typedeflist	: vardecl zargs
		{
			newtype(curtypedef, $1, $2);
		}
		| typedeflist ',' vardecl zargs
		{
			newtype(curtypedef, $3, $4);
		}
		;

ztname		: tname
		| Taggregate
		{ $$ = nil; }
		| Tadt
		{ $$ = nil; }
		| Tunion
		{ $$ = nil; }
		/*
		 * `typedef struct Tag Alias;`/`typedef struct Tag *Alias;`
		 * (Tag fresh, forward-declared inline - real C's `typedef
		 * struct lua_State lua_State;`) are NOT handled here: a
		 * `Taggregate Tid` alternative right here would collide for
		 * real with the bare-Taggregate case just above (Alef's own,
		 * already-working `typedef aggr Foo;`, Foo the ALIAS there,
		 * not a tag - genuinely ambiguous with one token of
		 * lookahead). Handled at the lexer level instead - see
		 * rawlex()'s wrapper in lex.c, which collapses a fresh tag
		 * straight to its own Ttypename in exactly those two shapes,
		 * so `tname`'s (`sclass xtname`'s `xtname: Ttypename`) plain
		 * alternative above already covers them - no grammar needed.
		 *
		 * `typedef union Tag { members } Alias;` (Tag fresh, WITH a
		 * body - real C's `typedef union Value {...} Value;`,
		 * lobject.h) is different: the lexer can collapse a short,
		 * bounded lookahead, but can't parse an arbitrarily long
		 * memberlist itself, so this DOES need real grammar - mirrors
		 * typespec's own `Taggregate/Tunion ztag '{' memberlist '}'
		 * ztag` shape exactly (down to reusing buildtype() - the
		 * same function decl's `typespec ';'` case calls), just
		 * returning the built Type* instead of leaving it for a
		 * separate statement-level action to pick up. Unambiguous
		 * here specifically because the lexer already turned the
		 * fresh tag into a Ttypename token (ztag's own existing
		 * Ttypename alternative) before the parser ever sees it -
		 * nothing else reachable from ztname shifts on Ttypename
		 * right after Taggregate/Tunion, unlike the genuinely
		 * ambiguous Tid case above.
		 */
		| Taggregate Ttypename
		{
			/* redundant - the lexer already pre-marked this tag
			 * Ttypename before ever handing it to the parser
			 * (see rawlex()'s own note) - kept only for
			 * parity/clarity with typespec's own mark action. */
			$2.s->lexval = Ttypename;
		}
		'{' memberlist '}'
		{
			/*
			 * No closing-tag repetition here (unlike typespec's
			 * own trailing `ztag`, `struct Foo {...} Foo;`'s
			 * OPTIONAL redundant-tag-again style): the second
			 * name in `typedef union Value {...} Value;` is the
			 * typedef's ALIAS, consumed separately by `vardecl`
			 * right after ztname finishes (`Tnewtype ztname
			 * vardecl zargs ';'`) - not another ztag here. Adding
			 * one anyway would conflict for real with vardecl's
			 * own bare-Tid start, the same shift/reduce ambiguity
			 * the opening tag had before switching it from `ztag`
			 * to a direct `Ttypename` above.
			 *
			 * nextistid() (lex.c): C's tag and ordinary-identifier
			 * namespaces are separate - `typedef union Value {...}
			 * Value;` reuses the SAME spelling for both, legal in
			 * C precisely because they never collide there. Alef's
			 * own symbol table has one unified namespace instead,
			 * so without this, the alias occurrence right after -
			 * same spelling, same Sym*, now marked Ttypename above
			 * - would no longer lex as a plain Tid at all, and
			 * `vardecl` has no alternative that accepts a
			 * Ttypename (adding one reopens this exact ambiguity
			 * one token earlier - tried and reverted). Called here,
			 * after the body closes rather than at the mark action
			 * above, so a genuine self-reference to the tag INSIDE
			 * its own body (`struct Foo *next;` as a member of
			 * `Foo` itself) is never mistaken for the alias.
			 */
			Node *tag, *tmp;

			tag = an(ONAME, nil, nil);
			tag->sym = $2.s;
			tmp = an(OAGDECL, an(OLIST, tag, nil), $5);
			buildtype(tmp);
			$$ = tmp->t;
			nextistid($2.s);
		}
		| Tunion Ttypename
		{
			$2.s->lexval = Ttypename;
		}
		'{' memberlist '}'
		{
			Node *tag, *tmp;

			tag = an(ONAME, nil, nil);
			tag->sym = $2.s;
			tmp = an(OUNDECL, an(OLIST, tag, nil), $5);
			buildtype(tmp);
			$$ = tmp->t;
			nextistid($2.s);
		}
		/*
		 * `typedef union { members } Alias;` (real C's
		 * `typedef union { StkId p; ptrdiff_t offset; } StkIdRel;`,
		 * lobject.h) - no tag at all, unlike the two alternatives
		 * just above. Unambiguous with the bare `Taggregate`/`Tunion`
		 * alternatives above (Alef's own `typedef aggr Foo;`): those
		 * reduce empty on ANY lookahead, but there is today no shift
		 * action at all on a '{' lookahead right after a bare
		 * Taggregate/Tunion within ztname (unlike the Ttypename case,
		 * which genuinely competes with the empty reduce and relies
		 * on bison's shift preference) - so adding a shift path for
		 * '{' here is pure addition, not a new conflict. Mirrors
		 * typespec's own anonymous-struct shape (`Taggregate ztag
		 * '{' memberlist '}' ztag` with both ztags empty), reusing
		 * the same nil-tag OLIST convention.
		 */
		| Taggregate '{' memberlist '}'
		{
			Node *tmp;

			tmp = an(OAGDECL, an(OLIST, nil, nil), $3);
			buildtype(tmp);
			$$ = tmp->t;
		}
		| Tunion '{' memberlist '}'
		{
			Node *tmp;

			tmp = an(OUNDECL, an(OLIST, nil, nil), $3);
			buildtype(tmp);
			$$ = tmp->t;
		}
		/*
		 * `typedef enum { members } Alias;` (real C's `typedef enum
		 * { OP_MOVE, ... } OpCode;`, lopcodes.h) - never previously
		 * reachable from ztname at all (unlike Taggregate/Tunion,
		 * there is no pre-existing bare `Tset` alternative here to
		 * conflict with), so this is a pure addition. An `enum` in C
		 * is just a set of named int constants plus an alias for
		 * `int` itself - exactly Alef's own `set` (typespec's `Tset
		 * ztag '{' setlist '}'`, coverset()/sname), so this reuses
		 * that machinery directly rather than inventing a second
		 * one: setbase resets the same way, the alias resolves to
		 * plain `int` the same way typespec's tagged case does via
		 * newtype(builtype[TINT], ...) when a tag IS given.
		 */
		| Tset
		{
			setbase = 0;
		}
		'{' setlist '}'
		{
			$$ = builtype[TINT];
		}
		/*
		 * `typedef enum Tag { members } Alias;` (real C's `typedef
		 * enum BinOpr {...} BinOpr;`, lcode.h; `typedef enum KOption
		 * {...} KOption;`, lstrlib.c) - Tag fresh, WITH a body,
		 * mirroring the Taggregate/Tunion Ttypename alternatives
		 * above exactly (down to why this is unambiguous: lex.c's
		 * own yylex() wrapper already turned the fresh tag into a
		 * Ttypename token before the parser ever sees it - see its
		 * own port note, extended to also cover Tset). Reuses
		 * typespec's own `Tset ztag '{' setlist '}'` machinery
		 * (setbase reset, newtype(builtype[TINT], ...)) rather than
		 * inventing a second path - an `enum` is always plain `int`
		 * underneath, there is no separate buildtype()-built Type to
		 * construct the way aggr/union need.
		 */
		| Tset Ttypename
		{
			setbase = 0;
		}
		'{' setlist '}'
		{
			Sym *sym;
			Type *tenum;

			sym = $2.s;
			/* typespec's own `Tset ztag '{' setlist '}'` rule, above,
			 * has the full story on why this needs its own per-tag
			 * Type object (`->tag` set) instead of bare
			 * `builtype[TINT]` - identical reasoning, just the
			 * combined `typedef enum Tag {...} Alias;` shape instead
			 * of the plain declaration one.
			 *
			 * Registered DIRECTLY here (`sym->ltype = tenum`, with its
			 * own inline redeclaration check) rather than routed
			 * through newtype() - that rule's own note explains why:
			 * newtype()'s identity check (decl.c) can't tell "first,
			 * real declaration of this tag" apart from "harmless
			 * repeat mention" once `tenum->tag` is set before the
			 * call, so calling it here (this IS the tag's own first
			 * and only body-bearing declaration, exactly like
			 * Taggregate/Tunion's own sibling alternatives just above,
			 * which call buildtype() directly for the same reason -
			 * buildtype() has this exact same inline check built in)
			 * would silently accept a genuinely conflicting second
			 * `typedef enum Tag {...} Whatever;` for the same fresh
			 * Tag instead of diagnosing it.
			 */
			tenum = at(TINT, nil);
			tenum->tag = sym;
			if(sym->ltype && sym->ltype->type != TXXX)
				diag(nil, "%s redeclared type specifier %T", sym->name, sym->ltype);
			sym->ltype = tenum;
			sym->lexval = Ttypename;
			$$ = tenum;
			nextistid($2.s);
		}
		;

adtfunc		: Ttypename '.' name
		{
			/* `&$1`, not bare `$1` - decl.c's own adtfunc() has the
			 * full story on why this takes a `Tysym*` now instead of
			 * a `Tysym` by value. */
			$3->init = adtfunc(&$1, $3);
			$$ = $3;
		}
		| indsp Ttypename '.' name
		{
			$4->init = adtfunc(&$2, $4);
			$4->right = $1;
			$$ = $4;
		}
		;

typespec	: Taggregate ztag
		{
			if($2) {
				c_tag_start_def($2);
				$2->sym->lexval = Ttypename;
			}
		}
		'{' memberlist '}'
		{
			/*
			 * armtag(), not a trailing `ztag` here anymore (see
			 * its own note in lex.c for the full story): frees
			 * this exact spot - a bare Tid right after `}` - for
			 * `decl`'s own new `typespec vardecllist ';'`
			 * alternative (real C's `union { ... } name;`) to
			 * claim without a real grammar ambiguity, while the
			 * lexer alone keeps Alef's own repeat-the-tag idiom
			 * working exactly as before for the one spelling
			 * that would have mattered.
			 */
			armtag($2 ? $2->sym : nil);
		}
		{
			$$ = an(OAGDECL, an(OLIST, $2, nil), $5);
		}
		| Tunion ztag
		{
			if($2) {
				c_tag_start_def($2);
				$2->sym->lexval = Ttypename;
			}
		}
		'{' memberlist  '}'
		{
			armtag($2 ? $2->sym : nil);
		}
		{
			$$ = an(OUNDECL, an(OLIST, $2, nil), $5);
		}
		| Tadt ztag zpolytype
		{
			if($2) {
				$2->sym->lexval = Ttypename;
				$2->right = buildadt;
				buildadt = $2;
			}
			else
				diag(nil, "adt decl needs type name");
		}
		'{' memberlist '}'
		{
			/* armtag(), not a trailing ztag - same reasoning
			 * as Taggregate/Tunion's own, above. */
			armtag($2 ? $2->sym : nil);
		}
		{
			if($2) {
				buildadt = $2->right;
				$2->right = nil;
				$$ = an(OADTDECL, an(OLIST, $2, nil), $6);
				$$->poly = $3;
			}
			else
				$$ = nil;
		}
		| Tset ztag
		{
			setbase = 0;
			if($2) {
				Sym *sym;
				Type *tenum;

				c_tag_start_def($2);
				sym = $2->sym;
				sym->lexval = Ttypename;
				/*
				 * `at(TINT, nil)` (a FRESH object, matching plain
				 * `int`'s own real size/align but its OWN pointer -
				 * misc.c's own at(), copying builtype[TINT]'s size/
				 * align into a brand-new Type rather than reusing
				 * that one shared, global singleton directly) with
				 * `->tag` set to this enum's own tag symbol - NOT
				 * bare `builtype[TINT]` itself (this rule's own old
				 * shape). A real, confirmed gap this session found
				 * self-hosting this project's own compiler through
				 * itself (Makefile.alef): every OTHER real C
				 * aggregate kind (struct/union/adt) already gets its
				 * own per-declaration Type object with a real `->tag`
				 * back-reference to its own name (buildtype(), type3.c)
				 * - enum alone reused the one shared `builtype[TINT]`
				 * directly, with nowhere to record "this occurrence of
				 * plain int came from tag Foo" at all. Without an
				 * identity of its OWN, a LATER bare reference to the
				 * same tag (`typedef enum Foo Foo;`, lex.c's own
				 * yylex() wrapper collapsing it to a plain Ttypename
				 * lookup - mktypename()'s own `*t = *(s->ltype)` copies
				 * whatever `s->ltype` already points to field-by-field,
				 * including a real `->tag` for struct/union, but
				 * `builtype[TINT]->tag`/`->sym` are never set to
				 * anything for ANY plain int anywhere else in the
				 * whole program) has no way to prove "this is the same
				 * enum, not a genuine redeclaration" - newtype()'s own
				 * redeclaration check (decl.c) needs exactly this
				 * `->tag` to tell the two apart, the same way it
				 * already does for struct/union.
				 *
				 * Registered DIRECTLY here (`sym->ltype = tenum`),
				 * mirroring buildtype()'s own inline redeclaration
				 * check (type3.c) - not routed through newtype() the
				 * way this rule's old shape did. This IS the real,
				 * body-bearing declaration of the tag (`setlist`,
				 * just below, is never empty), so - exactly like
				 * buildtype(), called unconditionally on every real
				 * `struct`/`union` body - this action runs exactly
				 * once per genuine `enum Tag {...}` occurrence; a
				 * SECOND occurrence of the same tag with a body
				 * (`enum Foo {A}; enum Foo {B};`, a real conflict)
				 * reaches this exact action again and must still be
				 * rejected. The bodyless second-mention idiom
				 * (`typedef enum Foo Foo;`) never reaches this action
				 * at all (no `{...}` there) - it flows through the
				 * ordinary bodyless-typedef grammar into newtype()
				 * instead, where `->tag` (set here) is what lets its
				 * own check recognize "same tag, not a redeclaration".
				 * Routing the tag's OWN declaration through newtype()
				 * as well (this rule's own old shape) is what
				 * created a genuine false negative: newtype()'s check
				 * can only compare identity (`tspec->tag == sym`),
				 * which is unconditionally true for THIS call too
				 * (tenum->tag was just set to sym, right above) even
				 * on a real second, conflicting body - silently
				 * accepting it instead of diagnosing it.
				 */
				tenum = at(TINT, nil);
				tenum->tag = sym;
				if(sym->ltype && sym->ltype->type != TXXX)
					diag($2, "%s redeclared type specifier %T", sym->name, sym->ltype);
				sym->ltype = tenum;
			}
		}
		'{' setlist '}'
		{
			$$ = an(OSETDECL, nil, nil);
		}
		;

ztag		:
		{ $$ = nil; }
		| name
		| Ttypename
		{
			$$ = an(ONAME, nil, nil);
			$$->sym = $1.s;
		}
		;

zpolytype	:
		{ $$ = nil; }
		| '[' polytype ']'
		{
			$$ = $2;
		}
		;

polytype	: name
		{
			polytyp($1);
		}
		| Ttypename
		{
			$$ = an(ONAME, nil, nil);
			if($1.t->type != TPOLY) {
				diag(nil, "type parameter must be poly [%T]", $1.t);
				$$->t = at(TPOLY, 0);
				$$->sym = enter("POLY", Ttypename);
			}
			else {
				$$->t = $1.t;
				$$->sym = $1.s;
			}
		}
		| polytype ',' polytype
		{
			$1->left = $3;
			$$ = $1;
		}
		;

setlist		: sname
		| setlist ',' setlist
		{
			$$ = an(OLIST, $1, $3);
		}
		;

sname		:
		{ $$ = nil; }
		| name
		{
			$1->sym->lexval = Tsname;
			coverset($1);
		}
		| name '=' expr
		{
			$1->sym->lexval = Tsname;
			$1->left = $3;
			coverset($1);
		}
		;

name		: Tid
		{
			$$ = an(ONAME, nil, nil);
			$$->sym = $1;
		}
		;

memberlist	: decl
		{
			/* Same `curdecltype` close as `decllist`'s own note. */
			curdecltype = nil;
			$$ = $1;
		}
		| memberlist decl
		{
			curdecltype = nil;
			$$ = an(OLIST, $1, $2);
		}
		;

vardecllist	:
		{ $$ = nil; }
		| ivardecl
		| vardecllist ',' ivardecl
		{
			$$ = an(OLIST, $1, $3);
		}
		;

/*
 * Local declarator list: same as vardecllist, plus optional `(arglist)`
 * for a block-scoped function prototype (`extern T name(args);`). Kept
 * separate from vardecllist so file-scope `tname vardecl '(' arglist ')'`
 * stays unambiguous.
 */
localvarlist	:
		{ $$ = nil; }
		| localvar
		| localvarlist ',' localvar
		{
			$$ = an(OLIST, $1, $3);
		}
		;

localvar	: vardecl zargs
		{
			$1->alignreq = takealign();
			if($2 != nil) {
				/*
				 * Prototype: wrap name+args as OPROTO for
				 * localdecls() (decl.c). No istemp seed -
				 * there is no initializer to parse.
				 */
				$<node>$ = an(OPROTO, $1, $2);
			} else if(curdecltype != nil && !inaggrbody()){
				Type *t;
				Node *f;
				Tinfo *ti;

				t = curdecltype;
				for(f = $1->right; f; f = f->left)
					t = at(TIND, t);
				for(f = $1->left; f; f = f->right)
					t = at(TARRAY, t);
				ti = malloc(sizeof(Tinfo));
				memset(ti, 0, sizeof(Tinfo));
				ti->t = t;
				ti->s = $1->sym;
				ti->class = Automatic;
				ti->block = Scope;
				ti->istemp = 1;
				ti->next = $1->sym->instance;
				$1->sym->instance = ti;
				$<node>$ = $1;
			} else
				$<node>$ = $1;
		}
		zinit
		{
			/*
			 * Mid-rule above is $<node>3; zinit is $4.
			 */
			if($<node>3->type == OPROTO) {
				if($4 != nil)
					diag($<node>3, "function prototype cannot have an initializer");
				$$ = $<node>3;
			} else {
				$<node>3->init = $4;
				if($4 != nil && $4->type == OILIST)
					$4->t = $<node>3->t;
				/* a bad initializer is reported once and dropped:
				 * the store it becomes would be checked again */
				if(typechk($4, 0))
					$<node>3->init = nil;
				else
					rewrite($4);
				$$ = $<node>3;
			}
		}
		;

ivardecl	: vardecl
		{
			$1->alignreq = takealign();	/* `x __attribute__((aligned(N)))` */
			/*
			 * `curdecltype`'s own note (globl.h) has the full story:
			 * `Type *var = calloc(1, sizeof *var);` - vix/'s own real,
			 * pervasive idiom - needs `var`'s own Sym resolvable to a
			 * real type WHILE `zinit` (just below, `= calloc(...)`) is
			 * still being parsed, not only after. Deliberately does
			 * NOT touch `$1->t` itself (only `$1->sym->instance`, a
			 * SEPARATE thing - `term: name`-shaped references to
			 * `var` inside the initializer resolve through THAT, via
			 * the same `derivetype()` any other symbol reference
			 * already uses): the sibling seed just below
			 * (`$3->t = $1->t`) depends on `$1->t` staying nil here
			 * exactly as before - real C's own everyday short-brace
			 * idiom (`Pt p = {0};`, this compiler's own genuinely
			 * lenient handling of it, this file's OWN earlier note
			 * elsewhere in this session) would otherwise start
			 * failing "incomplete tuple/aggregate assignment" for
			 * EVERY local declaration in the whole codebase, not just
			 * the 12 real ones this fix targets.
			 *
			 * Only fires when `curdecltype` is actually set (the two
			 * LOCAL-declaration callers that opt in, nlstmnt's own
			 * notes, plus the GLOBAL `decl: tname vardecllist ';'`
			 * rule's own - `Scope` is simply 0 out there, so the
			 * `ti->block = Scope`/`ti->class = Automatic` below still
			 * line up with atinfo()'s own reuse check either way: its
			 * real, permanent registration overwrites `->class` with
			 * the declaration's true one, `Global` here, regardless of
			 * this placeholder's own value). Covers a plain pointer/scalar declarator
			 * (`$1->left == nil`, no array dimension) THE SAME as an
			 * array one now (`char special[] = "...", *s = special;`
			 * - vix/'s own real, unmodified trigger, vix-cmds.c's own
			 * `is_file_pattern()` - a LATER sibling declarator's own
			 * initializer needing to see an EARLIER one, not just
			 * itself): an array's real ELEMENT COUNT can still depend
			 * on its own initializer (decl.c's applyarray() own note,
			 * genuinely unresolvable this early) - but a placeholder
			 * `TARRAY` with a real ->next (the array-to-pointer decay
			 * a plain reference like `special` needs to typecheck
			 * against `*BYTE` at all) needs no real size at all,
			 * `at()`'s own zero-filled default standing in fine for
			 * one nothing here ever reads. `Tinfo.istemp` (parl.h) -
			 * new, this same session - is what makes the entry safe
			 * to just leave in place: unlike an EARLIER version of
			 * this same mechanism (which had to POP it again the
			 * moment `zinit`, just below, finished, precisely because
			 * leaving it around tripped atinfo()'s own "already
			 * declared in this block" diagnostic the hard way -
			 * `SamChange *new = calloc(1, sizeof *new);`, unmodified
			 * vix/ sam.c), atinfo() (decl.c, its own matching note)
			 * now recognizes an `istemp` entry and skips right over
			 * it instead - so it can stay registered for as long as
			 * this whole `vardecllist` keeps parsing, exactly what a
			 * LATER sibling declarator needs to see an EARLIER one.
			 *
			 * Never inside an aggregate body: a member declarator is
			 * not an ordinary identifier, and nothing ever pops that
			 * seed again - `struct {long f;} u;` left `f` resolving to
			 * the member's orphan Tinfo for the rest of the function,
			 * hiding a parameter `f` (musl's __DOUBLE_BITS(__f), so
			 * isnan() was always 0).
			 */
			if(curdecltype != nil && !inaggrbody()){
				Type *t;
				Node *f;
				Tinfo *ti;

				t = curdecltype;
				for(f = $1->right; f; f = f->left)
					t = at(TIND, t);
				for(f = $1->left; f; f = f->right)
					t = at(TARRAY, t);
				ti = malloc(sizeof(Tinfo));
				memset(ti, 0, sizeof(Tinfo));
				ti->t = t;
				ti->s = $1->sym;
				ti->class = Automatic;
				ti->block = Scope;
				ti->istemp = 1;
				ti->next = $1->sym->instance;
				$1->sym->instance = ti;
			}
		}
		zinit
		{
			/*
			 * Original (verbatim): `$$->init = $2;` followed by
			 * `$$ = $1;` - writing through $$ *before* it's ever
			 * assigned $1. Once a rule has any explicit action,
			 * yacc/bison's default `$$ = $1` no longer applies;
			 * $$ starts as whatever was left in that stack slot by
			 * an unrelated earlier reduction. Harmless as long as
			 * nothing read the resulting ->init afterward - true
			 * everywhere this was known to matter until now: this
			 * port's C99 backend needs a function's local variable
			 * declarations (decl.c's own scopelocals(), reached via
			 * `pushdcl()`/`block[Scope]` below) with each one's
			 * fields intact, and reading back garbage here silently
			 * produced a wrong Node
			 * (observed: an array-typed local like
			 * `int nums[5];` came back wrapped in a stray OADDR
			 * instead of the plain ONAME every other local is).
			 * Write through $1 directly instead.
			 */
			$1->init = $3;
			/*
			 * A real bug found compiling real lcode.c: `type name =
			 * {a, b, c};` (a genuine aggregate initializer - lcode.c's
			 * own `static const expdesc ef = {VKINT, {0}, NO_JUMP,
			 * NO_JUMP};`) reaches typechk() below with `$3->t` still
			 * nil - type.c's own `case OILIST` (its `n->t == nil`
			 * branch) then has no idea `ef`'s own real declared type
			 * has REAL members to match against, and falls through to
			 * the generic "not disambiguated, guess tuple" path
			 * (tupleof()) instead - producing a generic AGGR type that
			 * then fails to match the real declared type entirely
			 * ("incompatible types: AGGR expdesc = TZ"). Seeding
			 * `$3->t = $1->t` first - the exact same thing ORET's own
			 * typecheck already does for a `return` statement whose
			 * expression is a real tuple/aggr (type.c's own note there)
			 * - lets type.c's OILIST case take its OWN real branch
			 * instead (`tasgninit()`, real member-by-member type
			 * checking against $1's own declared type) - decl.c's own
			 * localinit() (below in the pipeline) is what actually
			 * turns the now-correctly-typed result into real per-member
			 * assignments. `$1->t` is still genuinely nil for an
			 * ordinary LOCAL at this point (the mid-rule action just
			 * above deliberately never sets it - its own note has the
			 * full story), same as always - this seed stays a no-op
			 * for a plain local exactly like before, only a GLOBAL
			 * declaration (a completely different grammar rule) ever
			 * has a real `$1->t` here.
			 */
			if($3 != nil && $3->type == OILIST)
				$3->t = $1->t;
			typechk($3, 0);
			rewrite($3);
			$$ = $1;
		}
		;

zinit		:
		{ $$ = nil; }
		| '=' zelist
		{
			if($2 == nil)
				diag(nil, "missing initializer expression after '='");
			$$ = $2;
		}
		;

zelist		: zexpr
		| '[' expr ']' expr
		{
			$$ = an(OINDEX, $2, $4);
		}
		/*
		 * C99's OWN designated-initializer spelling - `'='` between
		 * the `[index]` and the value (real, standard C99 - `[' expr
		 * ']' expr`, just above, is this project's own native Alef
		 * spelling of the identical idea, no `=`). A real, confirmed
		 * gap self-hosting this project's own compiler through itself
		 * (Makefile.alef): misc.c's own `char not[Nrops] = { [OEQ] =
		 * ONEQ, ... };`/type2.c's own `char *tname[] = { [TXXX] =
		 * "UNRESOLVED", ... };` both use real C99 syntax, not Alef's
		 * own. Unambiguous with the alternative just above: the next
		 * token right after `]` is either `=` (this one) or the start
		 * of an expression (that one) - never both.
		 */
		/*
		 * C99 designators of any depth, `.a.b[2].c = value` (musl's
		 * siginfo_t/pthread_mutex_t initializers reach their members through
		 * anonymous unions, so the macro-expanded designator is a long
		 * chain): desig() (decl.c) nests one initializer list per
		 * component, exactly the `.a = { .b = { ... } }` form.
		 */
		| '[' expr ']' '=' expr
		{
			$$ = an(OINDEX, $2, $5);
		}
		| '[' expr ']' '=' '{' zelist '}'
		{
			$$ = an(OINDEX, $2, an(OILIST, $6, nil));
		}
		| dchain '=' expr
		{
			$$ = desig($1, $3);
		}
		| dchain '=' '{' zelist '}'
		{
			$$ = desig($1, an(OILIST, $4, nil));
		}
		| '.' stag expr
		{
			$$ = an(OINDEX, $3, nil);
			$$->sym = $2;
		}
		/*
		 * C99's OWN designated STRUCT-FIELD spelling - `.field =
		 * value` (a real `'='` between the tag and the value; the
		 * alternative just above, `.field value` with no `=`, is
		 * this project's own native Alef spelling of the identical
		 * idea) - the exact same real-vs-native-syntax split the
		 * `[index] = value`/`[index] value` pair just above already
		 * has, extended to struct fields for the same reason: vix/'s
		 * own real trigger (a large, unmodified real C editor),
		 * `static const KeyBinding table = { .action = &(KeyAction){
		 * .func = f, }, };` all over vix-prompt.c/vix-cmds.c. No new
		 * ambiguity: the token right after a fresh `stag` is either
		 * `=` (this one) or the start of an expression (the native
		 * one) - never both, same reasoning as the array case.
		 */
		/*
		 * A designated STRUCT-FIELD whose own value is ITSELF a
		 * nested brace-list (real C99, `Cell`'s own `.data` array
		 * member, ui-terminal.c's own real, unmodified `(Cell){
		 * .data = { '^', ctrl == 0x7f ? '?' : (char)(ctrl+0x40) },
		 * ... }`) - `expr` alone (the two alternatives just above)
		 * never includes a bare `{...}` sub-list at all (a nested
		 * aggregate initializer is its own grammar category in real
		 * C99 too, not an expression - only reachable elsewhere as a
		 * real COMPOUND LITERAL, `(Type){...}`, which this specific
		 * spot is never preceded by). Mirrors the array-designator
		 * pair's own identical `'[' expr ']' '{' zelist '}'`/`'['
		 * expr ']' '=' '{' zelist '}'` alternatives just below,
		 * `.field` in place of `[index]` - same reasoning, same
		 * shape, no new ambiguity (the token right after a fresh
		 * `stag`, or after its own `=`, is still never both `{` and
		 * the start of an `expr` at once).
		 */
		/*
		 * Nested designators, `.sin_addr.s_addr = x` (musl's
		 * getaddrinfo(), ualarm(), gethostbyaddr_r()): `.a.b = v` is
		 * exactly `.a = { .b = v }`, built that way.
		 */
		| '.' stag '{' zelist '}'
		{
			$$ = an(OINDEX, an(OILIST, $4, nil), nil);
			$$->sym = $2;
		}
		| '{' zelist '}'
		{
			$$ = an(OILIST, $2, nil);
		}
		| '[' expr ']' '{' zelist '}'
		{
			$$ = an(OINDEX, $2, an(OILIST, $5, nil));
		}
		| zelist ',' zelist
		{
			$$ = an(OLIST, $1, $3);
		}
		;

dchain		: '.' stag
		{
			$$ = an(ONAME, nil, nil);
			$$->sym = $2;
		}
		| dchain Tdot2 stag
		{
			Node *c;

			c = an(ONAME, nil, nil);
			c->sym = $3;
			$$ = an(OLIST, $1, c);
		}
		| dchain '[' expr ']'
		{
			$$ = an(OLIST, $1, an(OINDEX, $3, nil));
		}
		;

vardecl		: Tid arrayspec
		{
			$$ = an(ONAME, $2, nil);
			$$->sym = $1;
		}
		/*
		 * C's redundant-parens-around-a-declarator idiom (`(name)`,
		 * meaning exactly the same as a bare `name` - real C source
		 * uses this on function prototypes, e.g. lua.h's `lua_State
		 * *(lua_newstate) (...)`, sometimes to protect a name that
		 * might otherwise collide with a macro of the same spelling
		 * elsewhere). Distinct from the existing `'(' indsp Tid
		 * arrayspec ')' '(' arglist ')'` alternatives below (always
		 * require indsp - at least one `*`, for a function-POINTER-
		 * typed variable/field) - this one has neither indsp nor a
		 * baked-in arglist, so decl's own separate `tname vardecl
		 * '(' arglist ')' ';'` still supplies the parameter list.
		 */
		| '(' Tid arrayspec ')'
		{
			$$ = an(ONAME, $3, nil);
			$$->sym = $2;
		}
		| indsp '(' Tid arrayspec ')'
		{
			$$ = an(ONAME, $4, $1);
			$$->sym = $3;
		}
		| indsp Tid arrayspec
		{
			$$ = an(ONAME, $3, $1);
			$$->sym = $2;
		}
		/*
		 * Declarator name after `*` whose spelling is a typedef
		 * (`SCREEN *screen`). The name is not bound yet, so the
		 * lexer still yields Ttypename; accept it here. Later
		 * references use csymtab (BkObject) rather than a sticky
		 * rewrite of the Sym's lexval.
		 */
		| indsp Ttypename arrayspec
		{
			$$ = an(ONAME, $3, $1);
			$$->sym = $2.s;
		}
		/*
		 * `char (*p)[100]` - a variable that is a pointer to an array: the
		 * pointer levels apply AFTER the array dimensions (n->vlval,
		 * applytype()); the parameter form is in `arg`.
		 */
		| '(' indsp Tid arrayspec ')' arrayspec1
		{
			if($4 != nil)
				diag(nil, "array of pointers to array not supported");
			$$ = an(ONAME, $6, nil);
			$$->sym = $3;
			$$->vlval = $2;
		}
		| '(' indsp Tid arrayspec ')' '(' arglist ')'
		{
			$$ = an(OFUNC, an(OLIST, $4, $2), nil);
			$$->sym = $3;
			$$->proto = $7;
		}
		| indsp '(' indsp Tid arrayspec ')' '(' arglist ')'
		{
			$$ = an(OFUNC, an(OLIST, $5, $3), $1);
			$$->sym = $4;
			$$->proto = $8;
		}
		/*
		 * `T (*(*name)(inner-args))(outer-args)` — a variable or struct
		 * member that is a pointer to a function returning a pointer to
		 * a function. Outer arglist is stored in left->right of a
		 * double OLIST so it does not collide with the declarator's
		 * initializer in Node.init.
		 * left = OLIST(OLIST(arrayspec, inner_ind), outer_args)
		 * right = outer_ind; proto = inner_args.
		 */
		| '(' indsp '(' indsp Tid arrayspec ')' '(' arglist ')' ')' '(' arglist ')'
		{
			$$ = an(OFUNC, an(OLIST, an(OLIST, $6, $4), $13), $2);
			$$->sym = $5;
			$$->proto = $9;
		}
		;

arrayspec	:
		{ $$ = nil; }
		| arrayspec '[' zexpr ']'
		{
			$$ = an(OARRAY, $3, $1);
			typechk($3, 0);
			if($3 != nil && $3->t != nil)
				rewrite($3);
		}
		/*
		 * C99 array-parameter qualifiers, `int a[restrict]`, `int
		 * a[static 4]`, `int a[const 4]` (musl's regexec(),
		 * <stdlib.h>): pure optimizer/diagnostic hints - the
		 * parameter is a plain pointer either way, so they are
		 * accepted and dropped, like every other Tcqual.
		 */
		| arrayspec '[' arrayquals zexpr ']'
		{
			$$ = an(OARRAY, $4, $1);
			typechk($4, 0);
			if($4 != nil && $4->t != nil)
				rewrite($4);
		}
		;

arrayspec1	: '[' zexpr ']'
		{
			$$ = an(OARRAY, $2, nil);
			typechk($2, 0);
			if($2 != nil && $2->t != nil)
				rewrite($2);
		}
		| arrayspec1 '[' zexpr ']'
		{
			$$ = an(OARRAY, $3, $1);
			typechk($3, 0);
			if($3 != nil && $3->t != nil)
				rewrite($3);
		}
		;

arrayquals	: Tcqual
		| Tintern
		| arrayquals Tcqual
		| arrayquals Tintern
		;

indsp		: '*'
		{
			$$ = an(OIND, nil, nil);
		}
		| indsp '*'
		{
			$$ = an(OIND, $1, nil);
		}
		/*
		 * `Type *const` / `Type *restrict`: qualifier applies to the
		 * pointer level just built (outermost OIND). Stored in ival
		 * until applytype() stamps it onto the TIND Type.
		 */
		| indsp Tcqual
		{
			$$ = $1;
			if($$ != nil)
				$$->ival |= $2;
		}
		;


arglist		:
		{
			if(cmode) {
				/*
				 * C: `T f();` declares f WITHOUT parameter information
				 * (any call is accepted; a later prototype completes it) -
				 * not `f(void)`. Represented as an unprototyped `...`
				 * (ival 1 marks it, protocmp()).
				 */
				$$ = an(OVARARG, nil, nil);
				$$->ival = 1;
			} else {
				$$ = an(OPROTO, nil, nil);
				$$->t = builtype[TVOID];
			}
		}
		| arg
		| '*' xtname
		{
			$$ = an(OADTARG, nil, nil);
			$$->t = at(TIND, $2);
		}
		| '.' xtname
		{
			$$ = an(OADTARG, nil, nil);
			$$->t = $2;
		}
		| arglist ',' arg
		{
			$$ = an(OLIST, $1, $3);
		}
		;

arg		: xtname
		{
			$$ = an(OPROTO, nil, nil);
			$$->t = $1;
			/*
			 * `void longjmp(jmp_buf, int);` - a BARE unnamed
			 * parameter (no `*`, no `[]`, no name at all - the
			 * simplest of `arg`'s own alternatives here, bypassing
			 * `argproto()` entirely, unlike every sibling
			 * alternative below that already converts a
			 * TARRAY-typed parameter to a plain pointer) whose own
			 * type (`$1`/`xtname`) can STILL be `TARRAY` - real
			 * glibc's own `jmp_buf` genuinely is an array typedef
			 * (cshim/setjmp.h's own note; type3.c's `applytype()`/
			 * `argproto()` carry the identical fix for their own
			 * two call sites). Same conversion, same reasoning,
			 * third call site.
			 */
			if($$->t != nil && $$->t->type == TARRAY) {
				$$->t->type = TIND;
				$$->t->size = builtype[TIND]->size;
			}
		}
		/*
		 * A parameter's type never goes through `tname`/`sclass`
		 * (see arglist/arg above - always straight `xtname`), so
		 * `const`/`volatile`/`register`/`static` ahead of a
		 * parameter (`const char *s`, extremely common in real C)
		 * need their own leading-qualifier strip here, same
		 * ignore-and-recurse treatment as sclass's own Tcqual case.
		 */
		| Tcqual arg
		{
			if($2 != nil && $2->t != nil)
				$2->t = qualbase($2->t, $1);
			$$ = $2;
		}
		| xtname indsp arrayspec
		{
			$$ = argproto($1, $2, $3);
		}
		| xtname Tarraylb Tconst ']'
		{
			/*
			 * `unsigned short [3]` - an UNNAMED array parameter with
			 * no `*` at all (musl's own real <stdlib.h>, `double
			 * erand48(unsigned short [3]);`) - `xtname indsp
			 * arrayspec` just above always requires `indsp` (at
			 * least one `*`, `indsp`'s own grammar has no empty
			 * alternative), so a bare `[...]` right after the type
			 * with no indirection had no alternative to reduce
			 * through at all. `Tarraylb` (lex.c's own note - the
			 * `yylex()` branch that produces it - has the full LALR
			 * ambiguity story: this exact shape collides with
			 * `xtname`'s own `Ttypename '[' variant ']'`
			 * alternative, resolved by lexer feedback, not grammar
			 * restructuring) only ever gets emitted when the lexer
			 * has ALREADY confirmed a raw `Tconst` sits right after
			 * `[` - so this alternative only ever needs to match the
			 * single-constant-dimension shape actually found in real
			 * headers so far, not a general `zexpr` (a genuinely
			 * variable-length array bound could never appear in a
			 * literal `.h` prototype anyway) or more than one
			 * dimension (no real trigger for that yet either).
			 * `argproto()`'s own `indsp` parameter already tolerates
			 * nil (`mkcast()`'s own `while(n)` loop just returns
			 * `tbasic` unchanged when there's no indirection at all).
			 * `litcon()`, not a hand-built `OCONST` node: the exact
			 * same helper `term`'s own plain `Tconst` alternative
			 * already uses, so this dimension is built identically to
			 * any other integer literal in this grammar.
			 */
			$$ = argproto($1, nil, an(OARRAY, litcon($3, constdecimal), nil));
		}
		| xtname Tarrayelb ']'
		{
			/*
			 * `gid_t []` - an UNNAMED, EMPTY-bracket array parameter,
			 * no `*` at all (musl's own real <unistd.h>: `int
			 * getgroups(int, gid_t []);`) - the exact same missing-
			 * alternative gap `xtname Tarraylb Tconst ']'` just above
			 * fixes for a CONSTANT dimension, but for the completely
			 * EMPTY dimension instead. `Tarrayelb`, a SEPARATE token
			 * from `Tarraylb`: `lex.c`'s own note (the `t2 == '['`
			 * branch) has the full ambiguity story - turned out to
			 * be a real conflict too (`bison -Wcounterexamples`: 2
			 * new ones this time, not 1 - `variant` AND `Tchannel
			 * '(' variant ')' bufdim`'s own `bufdim`, both unable to
			 * ever be empty themselves, but the shift/reduce
			 * decision on plain `[' still has to happen before
			 * knowing that). Builds the exact same `OARRAY` shape an
			 * empty-`arrayspec` followed by one empty-`zexpr` bracket
			 * already would (`an(OARRAY, nil, nil)`) - `argproto()`
			 * already knows what to do with it.
			 */
			$$ = argproto($1, nil, an(OARRAY, nil, nil));
		}
		| xtname '(' indsp ')' '(' arglist ')'
		{
			$$= an(OPROTO, nil, nil);
			$$->t = $1;
			$$->t = at(TFUNC, $$->t);
			$$->t = mkcast($$->t, $3);
			$$->proto = $6;
		}
		/*
		 * `char (*)[100]` - an unnamed pointer-to-array parameter
		 * (musl's src/time/time_impl.h, __strftime_fmt_1()).
		 */
		| xtname '(' indsp ')' arrayspec
		{
			$$ = argptrarray($1, $3, $5);
		}
		| xtname indsp '(' indsp ')' '(' arglist ')'
		{
			$$= an(OPROTO, nil, nil);
			$$->t = mkcast($1, $2);
			$$->t = at(TFUNC, $$->t);
			$$->t = mkcast($$->t, $4);
			$$->proto = $7;
		}
		| Ttuple tuplearg
		{
			$$ = $2;
		}
		| xtname vardecl
		{
			/*
			 * `char *const lst[]` - an EMPTY-bracket array parameter,
			 * reduced through `vardecl` (general declarator syntax,
			 * shared with real variable declarations) rather than
			 * `arg`'s own simpler `xtname indsp arrayspec` alternative
			 * just above (`argproto()`) - lauxlib.h's own real
			 * trigger, unmodified Lua 5.4: `luaL_checkoption(lua_State
			 * *L, int arg, const char *def, const char *const lst[])`.
			 * `applytype()` (type3.c) - via `applyarray()` - used to
			 * reject ANY empty-bracket array outright unless it had a
			 * real initializer or was `extern` (correct for a REAL
			 * array declaration, wrong here: real C's own parameter
			 * rule always lets the OUTERMOST dimension be empty,
			 * regardless - a parameter array is ALWAYS just a pointer
			 * in the end anyway, see the `if($$->t->type==TARRAY)`
			 * conversion right below, already here before this fix).
			 * `applytype()`'s own new third `isparam` argument (also
			 * threaded through `applyarray()`) relaxes exactly that
			 * one case; every other caller (a real local/global/member
			 * declaration) passes 0, unchanged.
			 */
			applytype($1, $2, 1);
			$$ = $2;
			if($$->t->type == TARRAY) {
				$$->t->type = TIND;
				$$->t->size = builtype[TIND]->size;
			}
			/* Earlier parameters must be visible to later dims (`a[n]`). */
			c_param_bind($$);
		}
		| Tellipsis
		{
			$$ = an(OVARARG, nil, nil);
		}
		/*
		 * K&R identifier list `int f(a, b) int a; char *b; {...}`:
		 * a bare name is an `int` parameter until krdecls (below)
		 * retypes it.
		 */
		| Tid
		{
			$$ = an(ONAME, nil, nil);
			$$->sym = $1;
			applytype(at(TINT, nil), $$, 1);
			c_param_bind($$);
		}
		/*
		 * C: a parameter declared with function type - `int f(TTree *t)`
		 * (LPeg's lpcode.c) - is adjusted to pointer to function, the
		 * same declarator `int (*f)(TTree *t)` builds.
		 */
		| xtname Tid '(' arglist ')'
		{
			$$ = an(OFUNC, an(OLIST, nil, an(OIND, nil, nil)), nil);
			$$->sym = $2;
			$$->proto = $4;
			applytype($1, $$, 1);
			c_param_bind($$);
		}
		| xtname indsp Tid '(' arglist ')'
		{
			$$ = an(OFUNC, an(OLIST, nil, an(OIND, nil, nil)), $2);
			$$->sym = $3;
			$$->proto = $5;
			applytype($1, $$, 1);
			c_param_bind($$);
		}
		| xtname '(' Tid ')' '(' arglist ')'
		{
			/* `int (catf) (int)` (LPeg's lptree.c): the same, parenthesized */
			$$ = an(OFUNC, an(OLIST, nil, an(OIND, nil, nil)), nil);
			$$->sym = $3;
			$$->proto = $6;
			applytype($1, $$, 1);
			c_param_bind($$);
		}
		;

/*
 * `unsigned a:3, b:5, c;`: a declarator list that starts with a named
 * bitfield. Each element is an OCOMMA(declarator, width) pair (width
 * nil for a plain member, declarator nil for `:n` padding), applied in
 * order by bitfieldlist() (decl.c).
 */
bflist		: vardecl ':' expr
		{
			$$ = an(OCOMMA, $1, $3);
		}
		| bflist ',' vardecl ':' expr
		{
			$$ = an(OLIST, $1, an(OCOMMA, $3, $5));
		}
		| bflist ',' vardecl
		{
			$$ = an(OLIST, $1, an(OCOMMA, $3, nil));
		}
		| bflist ',' ':' expr
		{
			$$ = an(OLIST, $1, an(OCOMMA, nil, $4));
		}
		;

/* K&R parameter declarations between `)` and the body: krapply() (decl.c) */
krdecls		:
		{ $$ = nil; }
		| krdecls tname krnames ';'
		{
			curdecltype = nil;
			$$ = an(OLIST, $1, krtype($2, $3));
		}
		;

krnames		: vardecl
		| krnames ',' vardecl
		{
			$$ = an(OLIST, $1, $3);
		}
		;

tuplearg	: tname
		{
			$$ = an(OPROTO, nil, nil);
			$$->t = $1;
		}
		| tname '(' indsp ')' '(' arglist ')'
		{
			$$= an(OPROTO, nil, nil);
			$$->t = $1;
			$$->t = at(TFUNC, $$->t);
			$$->t = mkcast($$->t, $3);
			$$->proto = $6;
		}
		| tname vardecl
		{
			/* A `tuple`-typed argument (`arg: Ttuple tuplearg`, just
			 * above) is still a real function PARAMETER - same
			 * `isparam` reasoning as `arg: xtname vardecl`'s own note. */
			applytype($1, $2, 1);
			$$ = $2;
			if($$->t->type == TARRAY) {
				$$->t->type = TIND;
				$$->t->size = builtype[TIND]->size;
			}
		}
		;

/*
 * `autolist`/`autodecl` - the OLD, C89-only "every local declaration
 * comes before any statement in its own block" nonterminals - used to
 * live here. Removed, not just unused: keeping BOTH them AND
 * `nlstmnt`'s own new declaration alternatives (real C99 mixed
 * declarations-and-code, just below) created a genuine, unavoidable
 * reduce/reduce ambiguity (confirmed via `yacc -y -d -Wcounterexamples`,
 * 4 new shift/reduce + 38 new reduce/reduce) - right after `block`'s
 * own `'{' { enterblock(); }` (or `Tguard { enterblock(); }`),
 * `autolist`'s own empty alternative and `slist`'s own empty
 * alternative can BOTH reduce at the exact same lookahead point, and
 * either choice, followed by the identical declaration-shaped token
 * sequence, leads to a valid but DIFFERENT parse - genuinely
 * ambiguous, not a tooling limitation. `block` (just below) now uses
 * `slist` alone; every declaration reaches it through `nlstmnt`
 * instead.
 */
block		: '{'
		{ enterblock(); }
		slist
		{
			/*
			 * `scopeis()` (stack-offset assignment) still only needs
			 * to run ONCE, after every local in this block is known -
			 * still true here regardless of where in `slist` each one
			 * appeared syntactically, since each declaration's own
			 * `nlstmnt` action (just below) already called `pushdcl()`
			 * immediately, appending its own Tinfo onto `block[Scope]`
			 * the moment IT reduced - by the time `slist` itself
			 * finishes reducing, every declaration in this block has
			 * already run. `scopelocals()` (decl.c) - replacing the
			 * OLD `autolist`'s own raw declarator list - reads that
			 * same `block[Scope]` chain for `clocals()`'s own list of
			 * locals (cemit.c). Both called here, BEFORE
			 * `leaveblock()` (next): it doesn't free `block[Scope]`'s
			 * own memory, but does pop `Scope` itself, and both need
			 * the CURRENT block's own `Scope` to still be current.
			 */
			scopeis(context, Automatic);
			blockinits = scopelocals();
		}
		{ leaveblock(); }
		'}'
		{
			$$ = an(OBLOCK, $3, blockinits);
		}
		| Tguard
		{ enterblock(); }
		slist
		{
			scopeis(context, Automatic);
			blockinits = scopelocals();
		}
		{ leaveblock(); }
		'}'
		{
			$$ = an(OLBLOCK, $3, blockinits);
		}
		;

slist		:
		{ $$ = nil; }
		| slist stmnt
		{
			$$ = an(OLIST, $1, $2);
		}
		;

tbody		: '{' ctlist '}'
		{
			$$ = $2;
		}
		/*
		 * The reference manual's grammar says `'!' '{' clist '}'` here,
		 * expression cases - a slip: a guarded typeof is still a typeof,
		 * and its text calls `!{` a guarded caselist, of whatever kind.
		 */
		| Tguard ctlist '}'
		{
			$$ = an(OLBLOCK, $2, nil);
		}
		;

ctlist		:
		{ $$ = nil; }
		| ctlist tcase
		{
			Node *l;

			for(l = $1; l != nil && $2->type == OCASE; l = l->left)
				if(l->right != nil && l->right->type == OCASE &&
				   l->right->left->ival == $2->left->ival) {
					diag($2, "duplicate type in typeof case");
					break;
				}
			$$ = an(OLIST, $1, $2);
		}
		;

tcase		: Tcase typecast { settype($2); } ':' selslist
		{
			unsettype();
			$$ = an(OCASE, con(typesig($2)), $5);
		}
		| Tdefault ':' selslist
		{
			$$ = an(ODEFAULT, nil, $3);
		}
		;

cbody		: '{' clist '}'
		{
			$$ = $2;
		}
		| Tguard clist '}'
		{
			$$ = an(OLBLOCK, $2, nil);
		}
		;

clist		:
		{ $$ = nil; }
		| clist case
		{
			$$ = an(OLIST, $1, $2);
		}
		;

/*
 * Alef `select` case arms - must NOT accept nested `case`/`default`
 * as statements (that would shift/reduce against the next `clist`
 * arm). C99 `switch` uses `block` + labeled `stmnt` instead.
 */
selstmnt	: nlstmnt
		| Tid ':' selstmnt
		{
			$$ = an(OLIST, an(OLABEL, nil, nil), $3);
			$$->left->sym = $1;
		}
		;

selslist	:
		{ $$ = nil; }
		| selslist selstmnt
		{
			$$ = an(OLIST, $1, $2);
		}
		;

case		: Tcase expr ':' selslist
		{
			$$ = an(OCASE, $2, $4);
		}
		| Tcase expr Tellipsis expr ':' selslist
		{
			$$ = caserange($2, $4, $6);
		}
		| Tdefault ':' selslist
		{
			$$ = an(ODEFAULT, nil, $3);
		}
		;

rbody		: stmnt
		| Tid block
		{
			$$ = an(OLABEL, $2, nil);
			$$->sym = $1;
		}
		;

zlab		:
		{ $$ = nil; }
		| Tid
		{
			$$ = an(OLABEL, nil, nil);
			$$->sym = $1;
		}
		;

stmnt		: nlstmnt
		| Tid ':' stmnt
		{
			$$ = an(OLIST, an(OLABEL, nil, nil), $3);
			$$->left->sym = $1;
		}
		/*
		 * C99 labeled statements - legal anywhere a statement is,
		 * including inside another statement (Duff's device). The
		 * switch body's `block`/`slist` collects them; backends
		 * walk the whole tree for OCASE/ODEFAULT (skipping nested
		 * OSWITCH).
		 */
		| Tcase expr ':' stmnt
		{
			$$ = an(OCASE, $2, $4);
		}
		/* GNU `case A ... B:` - one label per value (caserange(), decl.c) */
		| Tcase expr Tellipsis expr ':' stmnt
		{
			$$ = caserange($2, $4, $6);
		}
		| Tdefault ':' stmnt
		{
			$$ = an(ODEFAULT, nil, $3);
		}
		;

info		:
		{ $$ = nil; }
		| ',' Tstring
		{
			$$ = strnode(context, $2, 0);
		}
		;

nlstmnt		: error ';'
		{ $$ = nil; }
		| Tstaticassert '(' expr ',' Tstring ')' ';'
		{
			staticassert($3, $5);
			$$ = nil;
		}
		| Tstaticassert '(' expr ')' ';'
		{
			staticassert($3, nil);
			$$ = nil;
		}
		/*
		 * GNU extended asm: `__asm__ __volatile__ ("syscall" : "=a"(ret)
		 * : "a"(n), "D"(a1) : "rcx", "r11", "memory");` - the only
		 * spelling musl uses. The template is plain text handed to the
		 * target's assembler (the isa/tables encoder) after operand
		 * substitution; see asmstmt() (decl.c).
		 */
		| Tasm asmquals '(' Tstring asmargs ')' ';'
		{
			$$ = asmstmt($4, $5);
		}
		/* basic asm as a block: `__asm ... __endasm;` */
		| Tasmblock
		{
			$$ = asmstmt($1, nil);
		}
		/*
		 * Real C99's "mixed declarations and code" - a local
		 * declaration is no longer required to sit before every
		 * other statement in its own block (the original,
		 * unconditional Plan9 Alef/C89 rule, formerly enforced by
		 * `block`'s own separate `autolist` - removed, see its own
		 * port note there) - it's just ANOTHER kind of statement now,
		 * interleaved wherever real C source puts it (lstrlib.c's own
		 * real trigger, unmodified Lua 5.4: `n = 5; const char
		 * *format = ...;` - a declaration AFTER an ordinary statement
		 * in the same block). `pushdcl()` runs immediately, right
		 * here, exactly where the declaration appears in the token
		 * stream (not batched at the block's own start anymore), and
		 * `localinit()` (decl.c) resugars any combined declare+init
		 * into a real assignment STATEMENT immediately too, right
		 * where the source itself puts it - substituting for
		 * `block`'s own former "resugar the whole autolist in one
		 * pass, right before leaveblock()" step, which only worked
		 * because every declaration was guaranteed to already be
		 * visible by then (all up front) - no longer true once
		 * interleaving is allowed, so each declaration now carries
		 * its own resugaring immediately instead.
		 *
		 * `xtname` (not `tname`): `tname`'s own tuple-type alternative
		 * (`sclass '(' tlist ')'`) would genuinely conflict with a
		 * statement's own leading `'('` (a parenthesized expression/
		 * cast) - confirmed BEFORE this addition even existed, by the
		 * OLD `autodecl`'s own note (this same reasoning, just never
		 * exercised against `nlstmnt` directly until now) - `xtname`
		 * has no such alternative, so no equivalent conflict here
		 * (confirmed via `yacc -y -d`, unchanged `%expect 2`).
		 */
		| sclass xtname
		{
			/*
			 * `curdecltype`'s own note (globl.h) has the full story -
			 * set right here, the moment the base type itself is
			 * known, so `ivardecl`'s own new mid-rule action (below)
			 * can register each declarator's real type EARLY, before
			 * its own initializer is parsed.
			 */
			curdecltype = $2;
		}
		localvarlist ';'
		{
			curdecltype = nil;
			$2 = withqual($2, ($1 >> QInClass) & Qmask);
			$2->class = $1 & 0xff;
			$$ = localdecls($2, $4);
			declalign = 0;
			declthread = 0;
		}
		| Ttuple tname
		{
			curdecltype = $2;
		}
		vardecllist ';'
		{
			curdecltype = nil;
			applytype($2, $4, 0);
			pushdcl($4, Automatic);
			$$ = localinit($4);
		}
		/*
		 * A LOCAL struct/union/adt/enum TYPE definition (a real body,
		 * `{ members }` - `typespec`'s own alternatives, not just a
		 * reference to one already declared) as its own statement,
		 * with or without trailing instance names - lstrlib.c's own
		 * real trigger, unmodified Lua 5.4: `struct cD { char c;
		 * union { LUAI_MAXALIGN; } u; };` (a dummy local struct used
		 * only for its own `sizeof`, no instances at all) - `xtname`
		 * (this rule's own earlier alternative, just above) has no
		 * alternative for DEFINING a new struct/union/adt/enum type,
		 * only referencing an existing one, so this shape reached
		 * `nlstmnt` with no match at all. Mirrors `decl`'s own
		 * top-level `sclass typespec vardecllist ';'` action exactly
		 * (buildtype()/simpledecl() there has no scope/`localinit()`
		 * concept - a global's own initializer, if any, is written
		 * directly into `data[]` by six_global(), never resugared
		 * into a real assignment statement the way a local's is) -
		 * `pushdcl()`/`localinit()` here instead, same as every other
		 * local declaration in this rule.
		 */
		| sclass typespec
		{
			/*
			 * `buildtype($2)` moved up here from this rule's own final
			 * action (just below, `rewrite`/`applytype`'s own note has
			 * that whole story) so `$2->t` is a real, known type BEFORE
			 * `vardecllist` (right after this action, i.e. the `{0}`-
			 * shaped short-brace initializer on a LOCAL, anonymous-
			 * aggregate-typed declarator like `struct {...} rotations[1]
			 * = {0};`) starts parsing - `curdecltype`'s own note
			 * (globl.h) has the general story on why: `ivardecl`'s own
			 * mid-rule action (just below, in `vardecllist`/`ivardecl`)
			 * seeds `zinit`'s own initializer typecheck with a REAL
			 * type only when `curdecltype != nil`, which this rule
			 * never set at all until now (only its two siblings just
			 * above did) - so `{0}` here never went through the OILIST/
			 * tasgninit() path `expandinit()` (decl.c) needs, and fell
			 * through to `localinit()`'s own plain-OASGN fallback
			 * instead, comparing the WHOLE array-of-struct type against
			 * a bare `0` - a real, confirmed "incompatible types"
			 * false positive self-hosting this project's own compiler
			 * through itself, vix/main.c's own real, unmodified trigger
			 * (`ka_selections_rotate()`'s own local `struct { Rotate
			 * *data; VixDACount count, capacity; } rotations[1] = {0};`,
			 * the identical real, unmodified `da_push()`/`da_reserve()`
			 * dynamic-array idiom this file's own `util.c`).
			 */
			if($2) {
				buildtype($2);
				/*
				 * `enum { ... } state;` (real C's own trigger,
				 * unmodified: lex.c's own `rawlex()` - a LOCAL,
				 * anonymous-OR-tagged enum given a trailing variable)
				 * needs a real type of its own to attach to that
				 * variable - buildtype()'s own leading `if(n->type ==
				 * OSETDECL) return;` (type3.c) deliberately never
				 * builds one (an enum is always plain `int`
				 * underneath, nothing to build), and parl.y's own
				 * `Tset ztag '{' setlist '}'`/`Tset Ttypename '{'
				 * setlist '}'` actions always return a bare
				 * `an(OSETDECL, nil, nil)` regardless of whether a tag
				 * was given - so `$2->t` is unconditionally nil for
				 * EVERY enum, and without this, the `if($2->t)` guard
				 * just below would skip attaching any type at all to
				 * a trailing variable here, the same nil-`->t` crash
				 * this rule's own sibling note (just below) already
				 * found and fixed for a struct/union/adt case.
				 * `at(TINT, nil)` - a FRESH object, not the shared
				 * global `builtype[TINT]` singleton - for the exact
				 * same reason the tagged-enum registration itself
				 * needs one (this file's own `Tset ztag '{' setlist
				 * '}'` action, above): applytype() (just below)
				 * mutates `n->t->class` in place, and doing that to
				 * the one shared `int` every other plain `int`
				 * anywhere else in the whole program also points at
				 * would corrupt all of them. Unconditional now (no
				 * longer gated on a trailing `vardecllist` being
				 * non-nil - that hasn't even been parsed yet at this
				 * point) - harmless either way, a bare `enum {...};`
				 * with no trailing variable just leaves this fresh,
				 * unused Type object to be garbage-collected with
				 * everything else.
				 */
				if($2->type == OSETDECL)
					$2->t = at(TINT, nil);
				if($2->t)
					curdecltype = $2->t;
			}
		}
		vardecllist ';'
		{
			curdecltype = nil;
			if($2) {
				/*
				 * `rewrite($4); applytype($2->t, $4, 0);` - missing
				 * here entirely until now, unlike the top-level
				 * sibling rule this one's own comment already claims
				 * to mirror "exactly" (decl's own `sclass typespec
				 * vardecllist ';'`, just above) - THAT one routes
				 * through simpledecl(), which does both of these
				 * itself; this one went straight to pushdcl()/
				 * localinit() instead, never once attaching $2's own
				 * type to $4's declarator(s). A real, confirmed crash
				 * self-hosting this project's own compiler through
				 * itself (Makefile.alef): codegen_c.c's own
				 * `static struct { char *name; Node **p; } rt[] =
				 * {...};` (a LOCAL, anonymous-struct-typed array
				 * variable, real C's `static const struct {...}
				 * priority[] = {...};` idiom) - pushdcl()'s own
				 * atinfo() dereferencing `rt`'s own never-set `->t`
				 * (still nil) crashed the compiler outright rather
				 * than diagnosing anything. Guarded the same way the
				 * top-level rule's own `$2->t->class = $1` already is
				 * - a bare `enum {...};` (Tset) has no `$2->t` at all
				 * (buildtype()'s own leading `if(n->type==OSETDECL)
				 * return;`) and never has a real vardecllist to
				 * attach a type to either.
				 */
				if($2->t) {
					rewrite($4);
					$2->t = withqual($2->t, ($1 >> QInClass) & Qmask);
					$2->t->class = $1 & 0xff;
					applytype($2->t, $4, 0);
				}
				pushdcl($4, Automatic);
				$$ = localinit($4);
			} else
				$$ = nil;
		}
		/*
		 * A real C99 LOCAL typedef (`typedef struct {...} Name;` - real,
		 * standard C, scoped to the enclosing block) - `decl`'s own
		 * top-level `Tnewtype ztname vardecl zargs ';'` rule (mirrored
		 * here verbatim) previously had no `nlstmnt` counterpart at all:
		 * `Tnewtype` never appeared anywhere in this whole nonterminal.
		 * vix/'s own real, unmodified trigger (vix-lua.c's own
		 * `communicate_func()`, a local `typedef struct { luaL_Stream
		 * stream; Process *handler; } ProcessStream;` used only within
		 * that one function's own body).
		 *
		 * Deliberately NOT real block-scoped (newtype()'s own
		 * `sym->lexval`/`sym->ltype` mutation, decl.c, is permanent, file-
		 * wide - no leaveblock()-driven unwind the way a local VARIABLE's
		 * own `sym->instance` chain already gets): a genuinely proper
		 * fix would need the same kind of temporary-registration-and-pop
		 * machinery `curdecltype`'s own note (globl.h) already documents
		 * for local variables, extended to a SECOND field pair
		 * (`lexval`/`ltype`) real typedefs use instead - real, but not
		 * needed by any actual trigger yet (vix/'s own local typedef
		 * names are all unique across the whole amalgamated file, so
		 * leaking file-wide causes no real collision) - narrow, not
		 * speculative, same as every other cshim/front-end gap in this
		 * project's own notes; deferred until a real name collision
		 * between two DIFFERENT local typedefs actually turns one up.
		 */
		| Tnewtype ztname vardecl zargs ';'
		{
			newtype($2, $3, $4);
			$$ = nil;
		}
		| zfexpr ';'
		{
			/*
			 * A tuple literal used as a bare statement - its own
			 * value is ALWAYS discarded at statement level, no
			 * matter what - can only sensibly be real C's comma
			 * operator, not a real Alef tuple (constructing one just
			 * to immediately throw it away serves no purpose - dead
			 * code, never real Alef style). term's own `'(' telist
			 * ')'` rule already retags a paren-list to OCOMMA when its
			 * FIRST element is void-typed (`(void)0, expr` - the
			 * everyday disabled-assertion-macro shape), but that
			 * heuristic alone still misreads real C's OTHER, more
			 * common shape - `(x++, api_check(...))`, lua/lapi.h's
			 * own `api_incr_top` - as a genuine tuple (wrapped in
			 * OILIST, that rule's own "not disambiguated, guess
			 * tuple" fallback) whenever the first element ISN'T void
			 * (a pointer increment, here). Retagging again here,
			 * unconditionally, at the one place a tuple's value is
			 * PROVABLY never needed, catches every such case term's
			 * own narrower heuristic missed - regardless of what type
			 * the first element has.
			 *
			 * `detuple()` (type.c, shared with OCOND/OCAND/OCOR/OASGN's
			 * own identical reasoning elsewhere) - not just this rule's
			 * own former one-level loop - because a NESTED mis-guessed
			 * tuple can sit as a plain LEAF of this statement's own
			 * top-level list (lvm.c's own real trigger, unmodified Lua
			 * 5.4: `Protect(exp)`'s `(savestate(L,ci), (exp),
			 * updatetrap(ci))` wraps `savestate(L,ci)` itself - ANOTHER
			 * parenthesized list, independently mis-guessed as its own
			 * tuple by the exact same gap - as `Protect`'s own first
			 * element). A one-level retag fixes the OUTER spine but
			 * leaves that inner OILIST leaf untouched; `detuple()`'s
			 * own recursion into both children of every retagged node
			 * catches it at any depth, not just the immediate leftmost
			 * leaf.
			 */
			$$ = detuple($1);
		}
		| block
		| Tcheck expr info ';'
		{
			$$ = an(OCHECK, $2, $3);
		}
		| Talloc elist ';'
		{
			$$ = an(OALLOC, $2, nil);
		}
		| Tunalloc elist ';'
		{
			$$ = an(OUALLOC, $2, nil);
		}
		| Trescue rbody
		{
			$$ = an(ORESCUE, $2, nil);
		}
		| Traise zlab ';'
		{
			$$ = an(ORAISE, $2, nil);
		}
		| Tgoto Tid ';'
		{
			$$ = an(OGOTO, nil, nil);
			$$->sym = $2;
		}
		/* GNU computed goto `goto *p;` (decl.c compgoto()) */
		| Tgoto '*' expr ';'
		{
			$$ = compgoto($3);
		}
		| Tprocess elist ';'
		{
			$$ = an(OPROCESS, $2, nil);
		}
		| Ttask elist ';'
		{
			$$ = an(OTASK, $2, nil);
		}
		| Tbecome expr ';'
		{
			$$ = an(OBECOME, $2, nil);
		}
		| Tselect cbody
		{
			$$ = an(OSELECT, $2, nil);
			$$ = guardsel($$, &$$->left, 0);
		}
		| Treturn zfexpr ';'
		{
			$$ = an(ORET, $2, nil);
		}
		| Tfor '(' zfexpr ';' zexpr ';' zfexpr ')' stmnt
		{
			$$ = an(OFOR, an(OLIST, $3, an(OLIST, $5, $7)), $9);
		}
		/*
		 * Real C99's `for(Type *var = init; cond; incr)` - a real
		 * DECLARATION as the loop's own init clause, not just an
		 * expression (`zfexpr`, the alternative just above - real,
		 * standard C since C99, but never accepted by this port's own
		 * grammar before now). vix/'s own real trigger, unmodified (a
		 * large real C editor): sam.c's own `for (const CommandDef
		 * *cmd = cmds; cmd && cmd->name; cmd++) {...}` and several
		 * siblings. `sclass xtname vardecllist` (not `tname`/
		 * `typespec` - `nlstmnt`'s OWN sibling alternatives, just
		 * above, already cover those for an ordinary statement-level
		 * declaration; this mirrors only the plain `xtname` one,
		 * the one real shape a for-loop's own init clause needs) -
		 * `sclass` can reduce from EMPTY, but its own token set
		 * (Tcqual/Textern/Tintern/Tprivate) is completely disjoint
		 * from `zfexpr`'s own possible starting tokens (an identifier,
		 * a constant, `(`, a unary operator, ...) - no new ambiguity,
		 * same reasoning `nlstmnt`'s own declaration-vs-statement
		 * split already relies on throughout.
		 *
		 * Desugared into EXACTLY the real C semantics: a fresh block
		 * scoped to just this loop (`enterblock()`/`leaveblock()`,
		 * mirroring `block`'s own action - the declared variable must
		 * NOT leak into the surrounding scope, real C's own rule)
		 * holding the declaration's own init statement (`localinit()`,
		 * the identical resugaring every other combined declare+init
		 * local already gets) immediately followed by an ordinary
		 * `OFOR` with an EMPTY init clause (`nil` - the real
		 * initialization already happened, once, in the statement
		 * right before it) - reusing the existing, already-working
		 * OFOR/OBLOCK codegen entirely unchanged, front-end sugar
		 * only.
		 */
		| Tfor '('
		{ enterblock(); $<node>$ = nil; }
		sclass xtname
		{
			/*
			 * `curdecltype`'s own note (globl.h) has the full story -
			 * set right here, the moment the base type itself is
			 * known, mirroring `nlstmnt`'s own `sclass xtname { ... }
			 * vardecllist ';'` sibling alternative exactly (its own
			 * matching note) - missing here, originally, is exactly
			 * why a `for`-loop's own declaration never got this same
			 * treatment: `for (char special[] = "...", *s = special;
			 * ...)` - vix/'s own real, unmodified trigger, vix-cmds.c
			 * - failed "undefined variable special" the identical way
			 * an ordinary statement-level declaration once did, before
			 * `curdecltype` existed at all.
			 */
			curdecltype = $5;
		}
		vardecllist
		{
			/*
			 * A MID-rule action, not part of this whole alternative's
			 * own final one (further below) - `pushdcl()` has to run
			 * NOW, the moment the declarator itself finishes parsing,
			 * for the SAME reason `nlstmnt`'s own `sclass xtname
			 * vardecllist ';'` sibling alternative already calls it
			 * immediately rather than waiting: `cond`/`incr` (`zexpr`/
			 * `zfexpr`, parsed NEXT, still ahead of us) reference this
			 * same loop variable (`cmd && cmd->name`/`cmd++`) - were
			 * this deferred to the rule's own final action (bison
			 * actions only ever run at the END of a production by
			 * default), the parser would still be looking it up as a
			 * plain, not-yet-declared Tid while parsing THOSE - real,
			 * confirmed failure mode ("undefined variable cmd") this
			 * session's own testing hit first. `localinit()` (the
			 * combined-declare+init resugaring, same as every other
			 * local) runs here too, for the same reason - its own
			 * result ($$, this mid-rule's own phantom slot) only
			 * needs to survive to the final action below, never
			 * consulted by anything parsed in between.
			 */
			curdecltype = nil;
			/*
			 * Apply `withqual()` before `applytype()`, same as the
			 * statement-level sibling (`sclass xtname ...
			 * vardecllist ';'`). Without it, `const`/`volatile` on
			 * `sclass` never reach the declared type, so later uses
			 * against `const`-qualified parameters falsely diagnose
			 * "assignment discards qualifiers".
			 */
			$5 = withqual($5, ($4 >> QInClass) & Qmask);
			$5->class = $4 & 0xff;
			applytype($5, $7, 0);
			pushdcl($7, Automatic);
			$<node>$ = localinit($7);
		}
		';' zexpr ';' zfexpr ')' stmnt
		{
			Node *fornode, *body, *initstmt;

			initstmt = $<node>8;
			scopeis(context, Automatic);
			blockinits = scopelocals();
			leaveblock();
			fornode = an(OFOR, an(OLIST, nil, an(OLIST, $10, $12)), $14);
			body = initstmt == nil ? fornode : an(OLIST, initstmt, fornode);
			$$ = an(OBLOCK, body, blockinits);
		}
		| Twhile '(' forexprlist ')' stmnt
		{
			$$ = an(OWHILE, $3, $5);
		}
		/* the `;` belongs to the do-while (C), or `if(c) do{...}while(0);
		 * else ...` - every do{}while(0) macro - leaves `else` orphaned */
		| Tdo stmnt Twhile '(' forexprlist ')' ';'
		{
			$$ = an(ODWHILE, $5, $2);
		}
		| Tdo stmnt Twhile '(' forexprlist ')'
		{
			$$ = an(ODWHILE, $5, $2);
		}
		| Tif '(' forexprlist ')' stmnt
		{
			$$ = an(OIF, $3, $5);
		}
		| Tif '(' forexprlist ')' stmnt Telse stmnt
		{
			$$ = an(OIF, $3, an(OELSE, $5, $7));
		}
		| Tpar block
		{
			$$ = an(OPAR, $2, nil);
		}
		/*
		 * C99 `switch (e) { ... }` uses a real `block` so `case` /
		 * `default` are ordinary labeled statements (see `stmnt`
		 * below) - Duff's device and musl's `vfprintf` (`else case
		 * 's':` / `label: case 'c':`) need cases nested inside
		 * `if`/`do`/`goto`-labels, not only as direct children of
		 * the switch body. Alef `select` keeps `cbody`/`clist`.
		 */
		| Tswitch expr block
		{
			$$ = an(OSWITCH, $2, $3);
			$$ = guardsel($$, &$$->right, 1);
		}
		| Ttypeof expr
		{
			$2->link = swstack;
			swstack = $2;
		} 
		tbody
		{
			swstack = $2->link;
			$$ = an(OSWITCH, $2, $4);
			$$ = guardsel($$, &$$->right, 0);
		}
		| Tcontinue zconst ';'
		{
			$$ = an(OCONT, nil, nil);
			$$->ival = $2;
		}
		| Tbreak zconst ';'
		{
			$$ = an(OBREAK, nil, nil);
			$$->ival = $2;
		}
		;

sizeofkw	: Tstorage
		{ $$ = 0; }
		| Talignof
		{ $$ = 1; }
		;

zconst		:
		{ $$ = 1; }
		| Tconst
		;

zexpr		:
		{ $$ = nil; }
		| expr
		;

/*
 * The `for(init; cond; incr)` clause real C's own comma operator
 * shows up in unparenthesized (lua/lapi.c's `reverse()`: `for(; from
 * < to; from++, to--)`) - real C's grammar defines `expression`
 * itself as a comma-separated chain of assignment-expressions, so
 * this needs no parens there at all, unlike everywhere else this
 * port's own C-compat comma operator already works (parl.y's own
 * `term`: `'(' telist ')'`, ONLY reachable inside parens, deliberately
 * disambiguated from Alef's own tuple literal by requiring a `void`-
 * typed first element - see that rule's own port note). No such
 * ambiguity here: Alef's own `for` never had anything using an
 * unparenthesized `,` in the init/increment clauses to begin with,
 * so this is a pure addition, not a second case competing with one.
 * Only `zexpr`'s own two clauses (init, increment) gained this - the
 * middle (condition) stays a single `expr`, matching every real
 * for-loop this port has compiled so far and real C convention (a
 * comma-chained loop CONDITION is legal C but vanishingly rare, and
 * every earlier occurrence of `expr` here already worked without it).
 * Builds a plain OCOMMA chain - gen_stmt()'s own OCOMMA case already
 * runs both sides purely for side effects (the same "statement list"
 * shape as `x, y;` - unrelated to whether OCOMMA appears via this
 * route or the parenthesized one), so this needed no new backend
 * code, only front-end grammar.
 */
zfexpr		:
		{ $$ = nil; }
		| forexprlist
		;

forexprlist	: expr
		| forexprlist ',' expr
		{
			$$ = an(OCOMMA, $1, $3);
		}
		;

expr		: castexpr
		/*
		 * Real C's ternary conditional (`cond ? a : b`) - `?`
		 * already has exactly the right precedence slot declared
		 * for it (between assignment and `||`, above) since Alef's
		 * OWN prefix `?`-operator (`'?' castexpr` - OCRCV, a
		 * channel receive-ready query) uses it too, and doesn't
		 * conflict here (it only ever starts a fresh term, never
		 * appears right after one). Alef's OTHER `?`-operator -
		 * `term '?'` (OCSND, send-ready) - genuinely did conflict:
		 * both it and this rule shift on a bare '?' right after an
		 * expr, and no precedence declaration resolves *which
		 * grammar rule* that shift is even part of - bison's
		 * default (shift) silently always picked OCSND's own path,
		 * breaking every real ternary (`1 ? 2 : 3` failed to
		 * parse). Resolved at the *lexer* instead, the same way as
		 * every other genuinely LALR(1)-unresolvable case in this
		 * grammar: yylex()'s own wrapper (lex.c) peeks one token
		 * past '?' and returns the distinct Tcsnd token when a bare
		 * `:` immediately follows (impossible for a real ternary -
		 * there's always a middle expr in between - but exactly
		 * OCSND's own always-a-complete-case-guard shape), leaving
		 * plain '?' unambiguous for this rule. `%prec '?'` still
		 * matters on its own, separately: without it, this rule's
		 * default precedence (from `':'`, its last terminal, which
		 * has none declared) left `a ? b : c * d` unable to decide
		 * whether `c * d` extends the ELSE branch (right, and what
		 * `%prec '?'` forces) or the whole ternary reduces first.
		 *
		 * `forexprlist`, not a bare `expr`, for the MIDDLE (true)
		 * branch only - real ISO C's own grammar (6.5.15) defines a
		 * ternary's middle branch as a full comma-including
		 * `expression`, while the ELSE branch stays a comma-free
		 * `conditional-expression` (`a ? b, c : d` is legal C, `a ? b
		 * : c, d` parses as `(a ? b : c), d` instead) - `expr` itself
		 * has no bare (unparenthesized) comma alternative anywhere in
		 * THIS grammar (real C's comma operator only reaches it
		 * through parens, `term`'s own `'(' telist ')'` rule - its
		 * own port note), so a bare `expr` here rejected exactly this
		 * shape outright. `forexprlist` (just below, `zfexpr`'s own
		 * rule - the SAME real comma-chain-without-parens gap real
		 * C's `for(...)` init/increment clauses already needed, its
		 * own port note has the full OCOMMA-building story) is reused
		 * here as-is rather than inventing a second one: vix/'s own
		 * real, unmodified trigger (util.c's own `da_push()` macro,
		 * `cond ? (reserve-if-needed, ptr) : ptr` - not itself
		 * parenthesized around the comma once macro-expanded) needs
		 * the identical "comma-chain, no surrounding parens, `:`
		 * unambiguously ends it" shape `;` already unambiguously ends
		 * for `for(...)`. No new conflict (confirmed via `bison
		 * -Wcounterexamples`, unchanged `%expect 2`): `forexprlist` is
		 * a strict superset of bare `expr` (its own base-case
		 * alternative), and `:` - unlike `,` itself - never
		 * legitimately continues a `forexprlist` the way `;` doesn't
		 * either, so the boundary stays exactly as unambiguous here
		 * as it already was there.
		 */
		| expr '?' forexprlist ':' expr	%prec '?'
		{
			$$ = an(OCOND, $1, an(OLIST, $3, $5));
		}
		| expr '*' expr
		{
			$$ = an(OMUL, $1, $3); 
		}
		| expr '/' expr
		{
			$$ = an(ODIV, $1, $3);
		}
		| expr '%' expr
		{
			$$ = an(OMOD, $1, $3);
		}
		| expr '+' expr
		{
			$$ = an(OADD, $1, $3);
		}
		| expr '-' expr
		{
			$$ = an(OSUB, $1, $3);
		}
		| expr Trsh expr
		{
			$$ = an(ORSH, $1, $3);
		}
		| expr Tlsh expr
		{
			$$ = an(OLSH, $1, $3);
		}
		| expr '<' expr
		{
			$$ = an(OLT, $1, $3);
		}
		| expr '>' expr
		{
			$$ = an(OGT, $1, $3);
		}
		| expr Tleq expr
		{
			$$ = an(OLEQ, $1, $3);
		}
		| expr Tgeq expr
		{
			$$ = an(OGEQ, $1, $3);
		}
		| expr Teq expr
		{
			$$ = an(OEQ, $1, $3);
		}
		| expr Tneq expr
		{
			$$ = an(ONEQ, $1, $3);
		}
		| expr '&' expr
		{
			$$ = an(OLAND, $1, $3);
		}
		| expr '^' expr
		{
			$$ = an(OXOR, $1, $3);
		}
		| expr '|' expr
		{
			$$ = an(OLOR, $1, $3);
		}
		| expr Tandand expr
		{
			$$ = an(OCAND, $1, $3);
		}
		| expr Toror expr
		{
			$$ = an(OCOR, $1, $3);
		}
		| expr '=' expr
		{
			$$ = an(OASGN, $1, $3);
		}
		| expr Tvasgn expr
		{
			$$ = an(OVASGN, $1, $3);
		}
		| expr Tcomm '=' expr
		{
			$$ = an(OASGN, an(OSEND, $1, nil), $4);
		}
		| expr Taddeq expr
		{
			$$ = an(OADDEQ, $1, $3);
		}
		| expr Tsubeq expr
		{
			$$ = an(OSUBEQ, $1, $3);
		}
		| expr Tmuleq expr
		{
			$$ = an(OMULEQ, $1, $3);
		}
		| expr Tdiveq expr
		{
			$$ = an(ODIVEQ, $1, $3);
		}
		| expr Tmodeq expr
		{
			$$ = an(OMODEQ, $1, $3);
		}
		| expr Trsheq expr
		{
			$$ = an(ORSHEQ, $1, $3);
		}
		| expr Tlsheq expr
		{
			$$ = an(OLSHEQ, $1, $3);
		}
		| expr Tandeq expr
		{
			$$ = an(OANDEQ, $1, $3);
		}
		| expr Toreq  expr
		{
			$$ = an(OOREQ, $1, $3);
		}
		| expr Txoreq expr
		{
			$$ = an(OXOREQ, $1, $3);
		}
		| expr Titer expr
		{
			$$ = an(OITER, $1, $3);
		}
		;

castexpr	: monexpr
		| '(' typecast ')' castexpr
		{
			$$ = an(OCONV, $4, nil);
			$$->t = $2;
		}
		/* `(struct { char c; long x; } *)0`: pointer cast to an inline-defined type */
		| '(' typespec indsp ')' castexpr
		{
			if($2 == nil)
				$$ = $5;
			else {
				buildtype($2);
				$$ = an(OCONV, $5, nil);
				$$->t = mkcast($2->t, $3);
			}
		}
		| '(' Talloc typecast ')' castexpr
		{
			$$ = an(OALLOC, $5, nil);
			$$->t = $3;
		}
		/*
		 * C99's compound literal (`(Type){...}`) - vix/'s own real
		 * trigger (a large, unmodified real C editor): `return
		 * (str8){0};`/`*left = (str8){...};`/`&(KeyAction){.func =
		 * f}` inside a static table, all over util.c/view.c/
		 * ui-terminal.c/vix-prompt.c/... Shares its own leading
		 * `'(' typecast ')'` with a real CAST (just above) -
		 * distinguished the same way real C's own grammar does, by
		 * what follows the closing `')'`: a cast is always followed
		 * by the START of another expression, a compound literal
		 * always by `'{'` - no lookahead needed beyond bison's own
		 * built-in one token, unlike this file's every other real
		 * cast/declarator ambiguity (`compoundlit()`, decl.c, does
		 * the actual work - see its own note there for why this is
		 * safe to build as an ordinary EXPRESSION, not a new
		 * statement-list/block-grammar shape).
		 */
		/*
		 * `(const char*[]){filename, NULL}` - a compound literal
		 * whose OWN target type is an empty-bracket ARRAY, not a
		 * plain scalar/struct `typecast` (just above) already
		 * covers - vix/'s own real trigger, unmodified (sam.c's own
		 * `for (const char **name = argv[1] ? &argv[1] : (const
		 * char*[]){filename, NULL}; ...)`). Deliberately NOT added
		 * as a new `typecast` alternative itself (tried first, then
		 * reverted): `typecast` is also reachable from `tname`'s own
		 * TUPLE-type-list context (`sclass '(' tlist ')'`), where
		 * `xtname` immediately followed by `'['` already means
		 * something else entirely (`Ttypename '[' variant ']'`,
		 * polymorphic type instantiation, `xtname`'s own earlier
		 * alternative) - confirmed a real, genuine LALR(1)
		 * shift/reduce conflict (`bison -Wcounterexamples`, 4 new
		 * ones) once tried there. Written directly against `castexpr`
		 * instead, `xtname`/`indsp` spelled out inline rather than
		 * reusing `typecast>`: this production is never reachable
		 * from that other TUPLE-list context at all, so no
		 * corresponding ambiguity here. `at(TARRAY, ...)` with size 0
		 * - `applyarray()`'s own existing "empty brackets, real count
		 * only ever knowable from the initializer" case (decl.c)
		 * already backfills a REAL declaration's size this same way;
		 * `compoundlit()`'s own matching note (decl.c) has the story
		 * for why THIS call site needs its own, separate backfill
		 * instead of reusing that path directly. Narrowed to
		 * requiring AT LEAST one `*` (`indsp`) before the brackets -
		 * `xtname` bare, immediately followed by `'['`, is genuinely
		 * ambiguous even written directly against `castexpr` like
		 * this (still `xtname`'s own internal `Ttypename '['
		 * variant ']'`/`Tchannel '(' variant ')' bufdim` alternatives
		 * doing the colliding, not `typecast` itself - confirmed via
		 * a second `-Wcounterexamples` run after moving this out of
		 * `typecast`) - real LALR(1), with its one token of
		 * lookahead, cannot tell "empty brackets" from "the START of
		 * a non-empty `variant`/`bufdim`" at the `'['` token itself,
		 * before whatever comes right after it. `indsp` first sidesteps
		 * this entirely (the token right after `xtname` is `'*'`, never
		 * `'['`, so this specific alternative's own reduction is never
		 * in competition with those other ones) - and matches the one
		 * real shape vix/'s own source needs anyway (`const char*[]`,
		 * an array of POINTERS - never a bare `Type[]` with no `*` at
		 * all).
		 */
		/*
		 * `(union{float _f; uint32_t _i;}){f}` - a compound literal
		 * that DEFINES its own anonymous aggregate type inline: the
		 * type-punning idiom musl's <libm.h> builds asuint()/asfloat()/
		 * asuint64()/asdouble() from, used by ~50 files in src/math.
		 * The type is built exactly as a local `union {...} u;`
		 * declaration's own is (buildtype(), nlstmnt's `sclass
		 * typespec` alternative).
		 */
		| '(' typecast ')' '{' zelist '}'
		{
			$$ = compoundlit($2, an(OILIST, $5, nil));
		}
		| '(' arrcasttype ')' '{' zelist '}'
		{
			$$ = compoundlit($2, an(OILIST, $5, nil));
		}
		| '(' typespec ')' '{' zelist '}'
		{
			if($2 == nil)
				$$ = nil;
			else {
				buildtype($2);
				$$ = compoundlit($2->t, an(OILIST, $5, nil));
			}
		}
		/*
		 * A compound literal is a postfix-expression in C, so it can be
		 * subscripted right away: `(size_t [3]){0, pos, len}[whence]`
		 * (musl's fmemopen()/open_memstream()). Kept in castexpr rather
		 * than term: in term, `sizeof (T)` followed by `{` (Alef's
		 * `switch sizeof(T) {`) becomes a shift/reduce conflict.
		 */
		| '(' typecast ')' '{' zelist '}' '[' expr ']'
		{
			$$ = an(OIND, an(OADD, compoundlit($2, an(OILIST, $5, nil)), $8), nil);
		}
		/* `(union { int i; char c; }){1}.c`: member of a compound literal */
		| '(' typecast ')' '{' zelist '}' '.' stag
		{
			$$ = an(ODOT, compoundlit($2, an(OILIST, $5, nil)), nil);
			$$->sym = $8;
		}
		| '(' typespec ')' '{' zelist '}' '.' stag
		{
			if($2 == nil)
				$$ = nil;
			else {
				buildtype($2);
				$$ = an(ODOT, compoundlit($2->t, an(OILIST, $5, nil)), nil);
				$$->sym = $8;
			}
		}
		;

/*
 * `xtname indsp '[' ']'`'s own note (castexpr, just above) has the
 * array-compound-literal story; this nonterminal only adds ONE more
 * thing on top - a leading `const`/`volatile`/... (`Tcqual`, real C's
 * everyday `const char*[]`) - dropped and recursed exactly the same
 * ignore-and-recurse way `typecast`'s own `Tcqual typecast`
 * alternative (just below) already handles it for every OTHER cast/
 * compound-literal shape: this compiler doesn't track const-ness as
 * part of a type's own identity at all (that alternative's own port
 * note has the full reasoning), so any number of them, in any order,
 * ahead of the real type is simply consumed and ignored. vix/'s own
 * real trigger, unmodified: sam.c's own `(const char*[]){filename,
 * NULL}`.
 */
arrcasttype	: xtname indsp '[' ']'
		{
			$$ = at(TARRAY, mkcast($1, $2));
			$$->align = $$->next->align;
		}
		/*
		 * `(struct iovec[]){...}`, `(unsigned short [3]){...}`,
		 * `(struct timespec [2]){...}`: array compound literals whose
		 * element type is not a pointer (musl's nscd_query(),
		 * srand(), utime()). The lexer already tells `[` `]` /
		 * `[` const `]` right after a type apart from the polymorphic
		 * `Ttypename '[' variant ']'` (Tarrayelb/Tarraylb, lex.c).
		 */
		| xtname Tarrayelb ']'
		{
			$$ = at(TARRAY, $1);
			$$->align = $$->next->align;
		}
		| Tcqual arrcasttype
		{
			$$ = qualbase($2, $1);
		}
		;

offdes		: stag
		{
			$$ = an(ODOT, nil, nil);
			$$->sym = $1;
		}
		| offdes '.' stag
		{
			$$ = an(ODOT, $1, nil);
			$$->sym = $3;
		}
		| offdes '[' expr ']'
		{
			$$ = an(OIND, an(OADD, $1, $3), nil);
		}
		;

genlist		: genassoc
		| genassoc ',' genlist
		{
			$$ = $1;
			$$->right = $3;
		}
		;

genassoc	: typecast ':' expr
		{
			$$ = an(OLIST, $3, nil);
			$$->t = $1;
		}
		| Tdefault ':' expr
		{
			$$ = an(OLIST, $3, nil);
			$$->t = nil;
		}
		;

typecast	: xtname
		| xtname indsp
		{
			$$ = mkcast($1, $2);
		}
		| xtname '(' indsp ')' '(' arglist ')'
		{
			Type *ft;

			/* `T (*)(args)`, `T (**)(args)`: the function type first, then
			 * one pointer level per `*` */
			ft = at(TFUNC, $1);
			ft->proto = an(OPROTO, $6, nil);
			$$ = mkcast(ft, $3);
		}
		/* Abstract form of T (*(*name)(args))(args), used by
		 * SQLite when casting dlsym to a function returning a callback. */
		| xtname '(' indsp '(' indsp ')' '(' arglist ')' ')' '(' arglist ')'
		{
			Type *ft;

			ft = at(TFUNC, $1);
			ft->proto = an(OPROTO, $12, nil);
			ft = at(TFUNC, mkcast(ft, $3));
			ft->proto = an(OPROTO, $8, nil);
			$$ = mkcast(ft, $5);
		}
		/*
		 * `char[96]`, `int (*)[4]` as type names (sizeof, casts, compound-
		 * literal types): musl's <sys/ioctl>-style tables and time_impl.h.
		 */
		/* `void *(*)(void *)`: pointer to a function returning a pointer */
		| xtname indsp '(' indsp ')' '(' arglist ')'
		{
			Type *ft;

			ft = at(TFUNC, mkcast($1, $2));
			ft->proto = an(OPROTO, $7, nil);
			$$ = mkcast(ft, $4);
		}
		| xtname Tarraylb expr ']'
		{
			/* the size may be any constant expression: `long[_NSIG/(8*sizeof(long))]` */
			typechk($3, 0);
			if($3 != nil && $3->t != nil)
				rewrite($3);
			$$ = at(TARRAY, $1);
			$$->align = $$->next->align;
			if($3->type != OCONST) {
				/* run-time count: only meaningful under sizeof (see OSTORAGE, type.c) */
				$$->size = 0;
				$$->dcltree = $3;
			} else {
				if($3->ival <= 0) {
					diag($3, "array size must be a positive constant");
					$3->ival = 1;
				}
				$$->size = $3->ival * $1->size;
			}
		}
		| xtname '(' indsp ')' arrayspec1
		{
			$$ = argptrarray($1, $3, $5)->t;
		}
		| Ttuple tname
		{
			$$ = $2;
		}
		/*
		 * `(const char *)b` - a real C cast with a leading type
		 * qualifier on the TARGET type (`const`/`volatile` ahead of
		 * the base type name inside the parens).  Apply via
		 * `qualbase()` so `(const char *)` and
		 * `(const char *(*)(args))` both put const on the char
		 * base, not on an intermediate pointer/TFUNC shell.
		 */
		| Tcqual typecast
		{
			$$ = qualbase($2, $1);
		}
		;

monexpr		: term
		| '*' castexpr 
		{
			$$ = an(OIND, $2, nil);
		}
		| '&' castexpr
		{
			$$ = an(OADDR, $2, nil);
		}
		| '+' castexpr
		{
			$$ = an(OADD, $2, con(0));
		}
		| '-' castexpr
		{
			$$ = an(OSUB, con(0), $2);
		}
		| Tdec castexpr
		{
			$$ = an(OEDEC, $2, nil);
		}
		| Tzerox castexpr
		{
			$$ = an(OXEROX, $2, nil);
		}
		| Tinc castexpr
		{
			$$ = an(OEINC, $2, nil);
		}
		| '!' castexpr
		{
			$$ = an(ONOT, $2, nil);
		}
		/* GNU label address `&&label` (decl.c labeladdr()) */
		| Tandand Tid
		{
			$$ = labeladdr($2);
		}
		/* GNU `__real__ z` / `__imag__ z`: type.c cxbuiltin() */
		| Trealpart castexpr
		{
			Node *f = an(ONAME, nil, nil);

			f->sym = enter("__builtin_creal", Tid);
			$$ = an(OCALL, f, $2);
		}
		| Timagpart castexpr
		{
			Node *f = an(ONAME, nil, nil);

			f->sym = enter("__builtin_cimag", Tid);
			$$ = an(OCALL, f, $2);
		}
		| '~' castexpr
		{
			$$ = an(OXOR, $2, con(-1));
		}
		| sizeofkw monexpr
		{
			$$ = an(OSTORAGE, $2, nil);
			$$->ival = $1;
		}
		| Tcomm castexpr
		{
			$$ = an(ORECV, $2, nil);
		}
		| '?' castexpr
		{
			$$ = an(OCRCV, $2, nil);
		}
		;

ztelist		: { $$ = nil; }
		| telist

tcomp		: expr
		| '{' ztelist '}'
		{
			$$ = an(OILIST, $2, nil);
			$$->t = at(TAGGREGATE, 0);
		}
		;

telist		: tcomp
		| telist ',' tcomp
		{
			$$ = an(OLIST, $1, $3);
		}

		term		: '(' telist ')'
		{
			/*
			 * `(a, b, ...)` is genuinely ambiguous between two
			 * languages sharing this syntax: Alef's OWN tuple
			 * operator (05_tuple.l: `return (b, a);`, `(a, b) =
			 * p;` - a real, actively-used feature, not something
			 * this port can just reinterpret away) and real C's
			 * comma operator (most commonly seen, in real C
			 * source, as `check_exp`-style assertion macros:
			 * `((void)0, real_expr)` when assertions are
			 * compiled out - lopcodes.h/llimits.h, by way of
			 * GETARG_B & friends).
			 *
			 * In C mode there is no Alef tuple: every `(a, b)`
			 * is the comma operator. In Alef, no tuple literal
			 * ever sensibly starts with a `void` member (there
			 * is nothing there to destructure into), so that
			 * remains the signal for C's comma when a `.l` file
			 * embeds the idiom. Same OLIST chain telist already
			 * built (left-nested, source order), just retyped
			 * throughout to OCOMMA in place - see type.c's and
			 * cemit.c's own port notes on OCOMMA for why no
			 * further rebuilding is needed.
			 */
			Node *p;

			$$ = $2;
			if($2->type == OLIST) {
				for(p = $2; p->type == OLIST; p = p->left)
					;
				if(cmode || (p->t && p->t->type == TVOID)) {
					for(p = $2; p->type == OLIST; p = p->left)
						p->type = OCOMMA;
				} else {
					$$ = an(OILIST, $2, nil);
					$$->t = at(TAGGREGATE, 0);
				}
			}
		}
		| sizeofkw '(' typecast ')'
		{
			$$ = an(OSTORAGE, nil, nil);
			$$->t = $3;
			$$->ival = $1;
		}
		/*
		 * `sizeof(struct { char a; char *b; })` - the type is defined
		 * inline (musl's getservbyname_r(): ALIGN); built like a local
		 * `struct {...} x;` declaration's own type.
		 */
		| sizeofkw '(' typespec indsp ')'
		{
			$$ = an(OSTORAGE, nil, nil);
			$$->ival = $1;
			if($3 != nil) {
				buildtype($3);
				$$->t = mkcast($3->t, $4);
			}
		}
		| sizeofkw '(' typespec ')'
		{
			$$ = an(OSTORAGE, nil, nil);
			$$->ival = $1;
			if($3 != nil) {
				buildtype($3);
				$$->t = $3->t;
			}
		}
		/*
		 * C's va_start/va_end/va_copy/va_arg - see parl.h's own
		 * port note by OVASTART for why these are opcodes, not
		 * ordinary declared functions: va_arg's second operand is a
		 * TYPE, not a value (exactly sizeof's own `Tstorage '('
		 * typecast ')'` shape just above - reused here), and even
		 * va_start/va_end/va_copy, which only take values, have no
		 * single real parameter type to declare for a plain Alef
		 * function (the object being started/copied could be any
		 * type at all - whatever the caller's own last named
		 * parameter happens to be).
		 */
		| Tvastart '(' castexpr ',' castexpr ')'
		{
			$$ = an(OVASTART, $3, $5);
		}
		| Tvaend '(' castexpr ')'
		{
			$$ = an(OVAEND, $3, nil);
		}
		| Tvacopy '(' castexpr ',' castexpr ')'
		{
			$$ = an(OVACOPY, $3, $5);
		}
		| Tvaarg '(' castexpr ',' typecast ')'
		{
			$$ = an(OVAARG, $3, nil);
			$$->t = $5;
		}
		/*
		 * C11 `_Generic(controlling, type: expr, ..., default: expr)`
		 * (glibc's <string.h> expands strchr/strpbrk/... through it
		 * when _GNU_SOURCE selects the C23 overloads). Resolved
		 * here, at parse time: only the selected association
		 * survives.
		 */
		/* `__builtin_offsetof(T, a.b[i].c)`: the constant &((T*)0)->a.b[i].c */
		| Toffsetof '(' typecast ',' offdes ')'
		{
			$$ = offsetofnode($3, $5);
		}
		| Tgeneric '(' expr ',' genlist ')'
		{
			$$ = genericsel($3, $5);
		}
		| term '(' zarlist ')'
		{
			$$ = an(OCALL, $1, $3);
			/* a call is where its callee is (clang) */
			if($1->srcline == $$->srcline)
				$$->srccol = $1->srccol;
		}
		| term '[' expr ']'
		{
			$$ = an(OIND, an(OADD, $1, $3), nil);
			$$->left->ubmark = Ubsubscript;	/* -fsanitize=bounds */
			/* reported at the array, as clang does */
			if($1->srcline == $$->srcline)
				$$->srccol = $$->left->srccol = $1->srccol;
		}
		| term '.' stag
		{
			$$ = an(ODOT, $1, nil);
			$$->sym = $3;
		}
		| '.' Ttypename '.' stag
		{
			$$ = an(OCONST, nil, nil);
			$$->t = at(TVOID, 0);
			$$->t = at(TIND, $$->t);
			$$->ival = 0;
			$$ = an(OCONV, $$, nil);
			$$->t = at(TIND, $2.t);
			$$ = an(OIND, $$, nil);
			$$ = an(ODOT, $$, nil);
			$$->sym = $4;
		}
		| term Tindir stag
		{
			$$ = an(ODOT, an(OIND, $1, nil), nil);
			$$->sym = $3;
		}
		| term Tdec
		{
			$$ = an(OPDEC, $1, nil);
		}
		| term Tinc
		{
			$$ = an(OPINC, $1, nil);
		}
		| term Tcsnd
		{
			/*
			 * Tcsnd, not a bare '?' - see yylex()'s own port note
			 * in lex.c for why real C's ternary needed this split.
			 */
			$$ = an(OCSND, $1, nil);
		}
		| name
		{
			/*
			 * C99 `__func__`: implicitly `static const char __func__[]
			 * = "fn";` in each function. Emit the current function's
			 * name as a string literal (e.g. assert.h).
			 */
			if(cmode && $1 != nil && $1->sym != nil &&
			   strcmp($1->sym->name, "__func__") == 0) {
				char *fn;

				fn = (curfunc != nil && curfunc->sym != nil)
					? curfunc->sym->name : "";
				$$ = strnode(context, mkstring("%s", fn), 0);
			} else {
				derivetype($1);
			}
		}
		| Tellipsis
		{
			$$ = vargptr();
		}
		| Tconst
		{
			$$ = litcon($1, constdecimal);
		}
		| Tnil
		{
			$$ = con(0);
			$$->t = at(TIND, builtype[TVOID]);
		}
		| Tsname
		{
			$$ = con($1);
		}
		| Tfconst
		{
			$$ = an(OCONST, nil, nil);
			$$->t = builtype[TFLOAT];
			$$->fval = $1;
		}
		| Tsfconst
		{
			$$ = an(OCONST, nil, nil);
			$$->t = builtype[TSFLOAT];
			$$->fval = $1;
		}
		| Tlfconst
		{
			/* $1 is an index into ldconsts[] (lex.c ldconst()): the exact
			 * extended value rides in ->aux, the nearest double in ->fval */
			$$ = an(OCONST, nil, nil);
			$$->t = builtype[TLFLOAT];
			$$->fval = ldconsts[(int)$1].d;
			$$->aux = ldconsts[(int)$1].ext;
		}
		/* imaginary constants (lex.c numsym): `(_Complex T){0, v}` */
		| Tifconst
		{
			$$ = imagconst(builtype[TFLOAT], $1, nil);
		}
		| Tsifconst
		{
			$$ = imagconst(builtype[TSFLOAT], $1, nil);
		}
		| Tlifconst
		{
			$$ = imagconst(builtype[TLFLOAT], ldconsts[(int)$1].d,
				ldconsts[(int)$1].ext);
		}
		/* GNU statement expression `({ ...; value; })`: type.c stmtexpr() */
		| Tsexpr
		{ enterblock(); }
		slist
		{
			scopeis(context, Automatic);
			blockinits = scopelocals();
		}
		{ leaveblock(); }
		'}' ')'
		{
			$$ = an(OBLOCK, an(OBLOCK, $3, blockinits), nil);
			$$->ival = StmtExpr;
		}
		| Tstring
		{
			$$ = strnode(context, $1, 0);
		}
		| '$' Tstring
		{
			$$ = strnode(context, $2, 1);
		}
		;

stag		: Tid
		| Ttypename
		{
			$$ = $1.s;
		}
		;

zarlist		:
		{ $$ = nil; }
		| elist
		;

elist		: expr
		| elist ',' expr
		{
			$$ = an(OLIST, $1, $3);
		}
		;

tlist		: typecast
		| typecast ',' tlist
		{
			$1->member = $3;
			$$ = $1;
		}
		;

tname		: sclass xtname
		{
			$$ = withqual($2, ($1 >> QInClass) & Qmask);
			$$->class = $1 & 0xff;
			/*
			 * `curdecltype`'s own note (globl.h) has the full story on
			 * WHY (letting a global's own initializer self-reference an
			 * earlier sibling array element, `&arr[i]` - vix/vix-modes.c's
			 * own real, unmodified `Mode vix_modes[]` trigger). WHY here,
			 * on `tname` itself, rather than a mid-rule action spliced
			 * into `decl`'s own `tname vardecllist ';'` alternative
			 * (tried first, reverted): `decl` has several OTHER
			 * alternatives sharing the identical `tname` prefix (function
			 * definitions, ADT methods, prototype-only decls) that do
			 * NOT go on to parse a `vardecllist` at all - splicing a new
			 * mid-rule reduction in right after `tname` forces an early,
			 * unconditional decision between those alternatives before
			 * the grammar has enough lookahead to make it, a real,
			 * confirmed shift/reduce conflict (`yacc -y -d`, 3 new ones
			 * beyond the pre-existing `%expect 2`). Attaching the same
			 * side effect to `tname`'s own, already-unambiguous
			 * reduction instead changes no grammar state at all (every
			 * alternative already reduces `tname` at the identical
			 * point, action or not). `Scope == 0` gates it to real
			 * top-level declarations only (`decl`'s own use, whether
			 * directly or nested inside a top-level aggregate's own
			 * `memberlist`) - `tname` is ALSO reachable from plain
			 * expressions nested inside a function body (`tuplearg`'s
			 * own tuple-member type, a tuple cast/literal) where `Scope
			 * != 0`, and setting a global purely for the side effect
			 * there, with no `decllist`/`memberlist` boundary nearby to
			 * ever clear it again, would leak a stale type into a LATER,
			 * unrelated local anonymous-struct-with-name declaration in
			 * the very same block (`nlstmnt`'s own `sclass typespec
			 * vardecllist ';'` alternative, which never sets/reads
			 * `curdecltype` itself, unlike its two siblings just above
			 * it) - this gate rules that out entirely.
			 *
			 * `!inaggrbody()` (lex.c) ALSO required, found the hard way
			 * (a real, confirmed "redeclared as prototype" false
			 * positive self-hosting this project's own compiler through
			 * itself: `alef-cc/parl.h`'s own `uchar align;` struct MEMBER,
			 * followed later by `alef-cc/globl.h`'s own real `ulong
			 * align(ulong, Type*);` top-level prototype declaration for
			 * a COMPLETELY different, unrelated `align()` FUNCTION).
			 * `Scope` alone can't tell "true top-level declaration" from
			 * "member of a top-level `aggr`/`union`/`adt` body" - a
			 * struct/union/adt's own member list is parsed via `decl`
			 * too (`memberlist: decl`, just below), at the identical
			 * `Scope == 0` (member lists never call `enterblock()`) -
			 * but a member's own name is never registered through
			 * `atinfo()`/`pushdcl()` at all (aggregate members are
			 * walked directly off the raw declarator nodes instead,
			 * `buildtype()`'s own note elsewhere) - so `ivardecl`'s own
			 * temporary, `istemp`-flagged Tinfo (its own mid-rule action
			 * note, just below) never gets "finalized"/cleared for a
			 * member the way a real variable's always eventually is:
			 * `align`'s Sym was left holding a permanent, never-cleaned
			 * `istemp` placeholder Tinfo from parsing `Type`'s own
			 * `align` MEMBER, still attached by the time the real
			 * top-level `align()` FUNCTION prototype tried to register
			 * against the very same Sym - `funproto()`'s own `if(ti->type
			 * != TFUNC) diag(...)` (decl.c) firing on a placeholder type
			 * that was never supposed to still be there. Excluding
			 * `inaggrbody()` avoids ever creating that placeholder for a
			 * member in the first place - correct anyway, independent of
			 * this bug: a member declaration never has an initializer to
			 * self-reference (nothing upstream of a `;` inside a member
			 * list), so the real fix never needed to cover it.
			 * `decllist`/`memberlist`'s own wrapping actions (just
			 * below/above) reset this back to nil right after EVERY
			 * top-level `decl` reduces, closing the only remaining leak
			 * window (one top-level decl's own tname side effect
			 * bleeding into the NEXT one, e.g. a function definition
			 * immediately followed by an anonymous-struct global).
			 */
			if(Scope == 0 && !inaggrbody())
				curdecltype = $$;
		}
		| sclass Ttuple '(' tlist ')'
		{
			$$ = withqual(unshape($4), ($1 >> QInClass) & Qmask);
			$$->class = $1 & 0xff;
			if(Scope == 0 && !inaggrbody())
				curdecltype = $$;
		}
		| sclass '(' tlist ')'
		{
			$$ = withqual(unshape($3), ($1 >> QInClass) & Qmask);
			$$->class = $1 & 0xff;
			if(Scope == 0 && !inaggrbody())
				curdecltype = $$;
		}
		;

protolist	: vardecl '(' arglist ')'
		{
			$$ = an(OLIST, an(OLIST, $1, $3), nil);
		}
		| vardecl '(' arglist ')' ',' protolist
		{
			$$ = an(OLIST, an(OLIST, $1, $3), $6);
		}
		;

variant		: typecast
		| typecast ',' variant
		{
			$1->variant = $3;
			$$ = $1;
		}
		;

xtname		:
		Tlint		{ $$ = at(TLINT, 0); }
		| Tluint	{ $$ = at(TLUINT, 0); }
		| Tint		{ $$ = at(TINT, 0); }
		| Tuint		{ $$ = at(TUINT, 0); }
		| Tsint		{ $$ = at(TSINT, 0); }
		| Tsuint	{ $$ = at(TSUINT, 0); }
		| Tchar		{ $$ = at(TCHAR, 0); }
		| Tbool
		{
			/*
			 * C99 `_Bool`: same 1-byte storage as TCHAR, but
			 * marked so OASGN/ORET/OCONV apply ISO 6.3.1.2
			 * truthiness (`!= 0`) instead of truncating to a
			 * byte - `bool b = opts & (1<<8)` must yield 1, not
			 * 0 (vix statusbar's real trigger).
			 */
			$$ = at(TCHAR, 0);
			$$->isbool = 1;
		}
		| Tfloat	{ $$ = at(TFLOAT, 0); }
		| Tsfloat	{ $$ = at(TSFLOAT, 0); }	/* C `float` (lex.c cmode): IEEE single */
		| Tvoid		{ $$ = at(TVOID, 0); }
		| Tbuiltinvalist
		{ $$ = builtinvalisttype(); }
		| Ttypename
		{ $$ = $1.t; }
		/* GNU/C23 `typeof(expr)` / `typeof(type)` (lex.c yylex) */
		| Ttypeofx '(' forexprlist ')'	/* gcc's stdatomic.h: typeof((void)0, *p) */
		{
			$$ = typeofexpr($3);
		}
		| Ttypeofx '(' typecast ')'
		{
			$$ = $3;
		}
		/* GNU `__auto_type x = e;`: autotypeof() (decl.c) */
		| Tautotype
		{
			$$ = autotypemark();
		}
		/*
		 * Trailing type qualifier after the base type name: `void volatile`,
		 * `int const` (ISO C: equivalent to a leading qualifier). Without
		 * it the lexer yields Tcqual where indsp/`*` was expected.
		 */
		| xtname Tcqual
		{
			$$ = withqual($1, $2);
		}
		| Ttypename '[' variant ']'
		{ $$ = polybuild($1.t, $3); }
		/*
		 * NOT supported (tried and reverted this session, see
		 * the current implementation/main.c's port notes): `struct Tag`/`union Tag`
		 * as a plain REFERENCE to an already-declared aggr/union
		 * (real C's everyday `struct Foo x;` after an earlier
		 * `struct Foo {...};`) - only defining one (`struct Foo
		 * {...};`, via typespec below) works. Adding a reference-only
		 * form here collides with typespec's own Taggregate/Tunion
		 * alternatives at the exact same parser state (decllist's
		 * start, and inside a `typedef`) - genuinely ambiguous with
		 * one token of lookahead (18 new shift/reduce conflicts, not
		 * this grammar's existing, understood 2), not a case bison
		 * resolves correctly by default. A real fix needs lexer
		 * feedback (lex.c deciding, from its own symbol table, that a
		 * tag already fully declared should hand the parser a
		 * different token than one still being defined) - real
		 * front-end work, not guessed at here.
		 */
		| Tchannel '(' variant ')' bufdim
		{
			$$ = at(TCHANNEL, $3);
			if($5 != nil)
				chani($$, $5);
		}
		/*
		 * C's composable integer keywords (`unsigned`/`signed`/
		 * `short`/`long`, optionally combined with `int`/`char`, in
		 * ANY order and - for `long`/`short` - optionally doubled/
		 * omitted) - Alef itself only ever had already-fused names
		 * for the same concepts (`uint`, `sint`, ...). `numspec`
		 * (below) folds the unsigned/signed/short/long part via left
		 * recursion, order-independent (numkw(), misc.c - see its own
		 * port note for why: this project's own compiler self-hosting
		 * through itself, Makefile.alef, is real C source that needs
		 * `short unsigned int`, the reverse of the single order this
		 * grammar used to accept); numspectype() (misc.c) then maps
		 * the final combination, plus an optional trailing `int`/
		 * `char` here, onto whichever already-fused type matches C's
		 * own promotion rules for it, not a new type - see its own
		 * port note for the full table (`unsigned char` is exactly
		 * Alef's `byte`/`char`, already unsigned; `long long` is
		 * exactly `lint`, already >=64 bits; `signed char` is the one
		 * case `signed` changes the result). `long double` likewise
		 * collapses onto `float` (already C `double` - see
		 * ctypename()): this port has no extended-precision type to
		 * give it separately.
		 */
		| numspec	%prec Tnumspec
		{ $$ = numspectype($1, 0, 0); }
		| numspec Tint
		{ $$ = numspectype($1, 1, 0); }
		| numspec Tchar
		{ $$ = numspectype($1, 0, 1); }
		/* `char unsigned`, `int long`: the base keyword may come first */
		| Tchar numspec	%prec Tnumspec
		{ $$ = numspectype($2, 0, 1); }
		| Tint numspec	%prec Tnumspec
		{ $$ = numspectype($2, 1, 0); }
		| Tclong Tfloat
		{ $$ = at(cmode ? TLFLOAT : TFLOAT, 0); }	/* C `long double` (x87); Alef keeps the 8-byte float */
		/* C99 `T _Complex` / `_Complex T`; a bare `_Complex` is `double _Complex`. */
		| Tfloat Tcomplex
		{ $$ = complextype(at(TFLOAT, 0)); }
		| Tsfloat Tcomplex
		{ $$ = complextype(at(TSFLOAT, 0)); }
		| Tclong Tfloat Tcomplex
		{ $$ = complextype(at(cmode ? TLFLOAT : TFLOAT, 0)); }
		| Tcomplex Tfloat
		{ $$ = complextype(at(TFLOAT, 0)); }
		| Tcomplex Tsfloat
		{ $$ = complextype(at(TSFLOAT, 0)); }
		| Tcomplex Tclong Tfloat
		{ $$ = complextype(at(cmode ? TLFLOAT : TFLOAT, 0)); }
		| Tcomplex
		{ $$ = complextype(at(TFLOAT, 0)); }
		;

numspec		: Tcunsigned
		{ $$ = numkw(0, NKunsigned); }
		| Tcsigned
		{ $$ = numkw(0, NKsigned); }
		| Tcshort
		{ $$ = numkw(0, NKshort); }
		| Tclong
		{ $$ = numkw(0, NKlong); }
		| numspec Tcunsigned
		{ $$ = numkw($1, NKunsigned); }
		| numspec Tcsigned
		{ $$ = numkw($1, NKsigned); }
		| numspec Tcshort
		{ $$ = numkw($1, NKshort); }
		| numspec Tclong
		{ $$ = numkw($1, NKlong); }
		/*
		 * `unsigned const char` (zlib gzread.c): a qualifier between
		 * the width/sign keywords and the base keyword, carried in
		 * the accumulator's high bits and applied by numspectype().
		 * Shifting it here (Tcqual binds tighter than Tnumspec) is
		 * always right: `unsigned const x` means the same as the
		 * `xtname Tcqual` reduction would have.
		 */
		| numspec Tcqual
		{ $$ = $1 | ((int)$2 << NKqshift); }
		;

bufdim		:
		{ $$ = nil; }
		| '[' expr ']'
		{
			$$ = $2;
		}
		;

sclass		:
		{
			$$ = Global;
			if(buildadt)
				$$ = Adtdeflt;
		}
		/*
		 * C's `const`/`volatile`/`restrict` pack into the high bits of
		 * the clas value (QInClass); `inline`/`register`/`_Noreturn`
		 * contribute 0. Storage class stays in the low bits. Left
		 * recursion keeps any order of qualifier and storage class
		 * (`extern const`, `const extern`, …). `static` is Tintern,
		 * not Tcqual.
		 */
		/*
		 * C's `const`/`volatile`/`restrict` pack into the high bits of
		 * the clas value (QInClass); `inline`/`register`/`_Noreturn`
		 * contribute 0. Storage class stays in the low bits.
		 */
		| sclass Tcqual		{ $$ = $1 | ((int)$2 << QInClass); }
		/* C11 `_Alignas(N)` / `_Alignas(type)`: every declarator of this
		 * declaration (decl.c applyalign()) */
		| sclass Talignas '(' expr ')'
		{
			long a;

			if(typechk($4, 0) == 0) {
				rewrite($4);
				if(!intconstval($4, &a) || a < 0 || (a & (a - 1)) != 0)
					diag($4, "_Alignas needs a power-of-two constant");
				else if(a > declalign)
					declalign = a;
			}
			$$ = $1;
		}
		| sclass Talignas '(' typecast ')'
		{
			if((int)layoutalign($4) > declalign)
				declalign = layoutalign($4);
			$$ = $1;
		}
		/* C11 `_Thread_local` / GNU `__thread`: decl.c applyalign() */
		| sclass Tthread	{ declthread = 1; $$ = $1; }
		| sclass Textern	{ $$ = ($1 & ~(0xff)) | External; }
		| sclass Tintern	{ $$ = ($1 & ~(0xff)) | Internal; }
		| sclass Tprivate	{ $$ = ($1 & ~(0xff)) | Private; }
		;
asmquals	:
		| asmquals Tcqual
		;

asmargs		:
		{ $$ = nil; }
		| ':' aoplist
		{ $$ = an(OASM, $2, nil); }
		| ':' aoplist ':' aoplist
		{ $$ = an(OASM, $2, $4); }
		| ':' aoplist ':' aoplist ':' aclobs
		{
			$$ = an(OASM, $2, $4);
			$$->vlval = $6;
		}
		/*
		 * `::` lexes as ONE token here (Titer, Alef's iterator
		 * operator) - the GNU asm spellings that put two colons
		 * side by side (`"" ::: "memory"`, `"" :: "r"(x)`,
		 * `"" : "=r"(x) :: "memory"`).
		 */
		| Titer aoplist
		{ $$ = an(OASM, nil, $2); }
		| Titer aoplist ':' aclobs
		{
			$$ = an(OASM, nil, $2);
			$$->vlval = $4;
		}
		| ':' aoplist Titer aclobs
		{
			$$ = an(OASM, $2, nil);
			$$->vlval = $4;
		}
		;

aoplist		:
		{ $$ = nil; }
		| aop
		| aoplist ',' aop
		{ $$ = an(OLIST, $1, $3); }
		;

aop		: Tstring '(' expr ')'
		{ $$ = asmop($1, $3, nil); }
		| '[' Tid ']' Tstring '(' expr ')'
		{ $$ = asmop($4, $6, $2); }
		;

aclobs		:
		{ $$ = nil; }
		| Tstring
		{ $$ = asmclob($1); }
		| aclobs ',' Tstring
		{ $$ = an(OLIST, $1, asmclob($3)); }
		;
%%
