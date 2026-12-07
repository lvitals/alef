/*
 * Ported from Plan9-Archive/alef sys/src/alef/port/globl.h: the
 * whole compiler's shared globals and cross-file prototypes. Include
 * after parl.h (and, in exactly one translation unit, with Extern
 * #defined to nothing rather than "extern", to get real storage for
 * the globals below - see main.c, not yet ported).
 *
 * Port notes:
 *  - Dropped the `#pragma varargck` block: it's a directive for the
 *    Plan 9 C compiler's own static format-string checker, meaningless
 *    to GCC/Clang (and, left in, triggers an "ignoring unknown
 *    pragma" warning under -Wall).
 *  - Dropped `becomentry`, `funentry`, `ipc`, `proghead` (all
 *    Inst*: "current position in the instruction stream being built"
 *    bookkeeping for the native backends) and the prototypes for
 *    `paramdep`/`pushjmp`/`popjmp`/`pushlab` (misc.c functions that
 *    only ever served that same native-codegen bookkeeping - see the
 *    prune note in misc.c). None of this is used anywhere outside
 *    that now-replaced backend machinery.
 *  - `asm` (flag[] use aside) is a variable name here, not a keyword,
 *    on Plan 9; both GCC and Clang treat `asm` as a reserved keyword
 *    (a GNU extension enabled even in -std=c99 mode), so it's renamed
 *    `Sasm` throughout - the same fix independently made by
 *    anton2920/alef-plan9port (see the corresponding component).
 */

#define CPP	"cpp"

Extern int	Owarn;
Extern int	Scope;
Extern int	acid;
Extern Type*	adtbfun;
Extern int	agundecl;
Extern int	Sasm;
Extern Biobuf*	bin;
Extern Tinfo*	block[Sdepth];
/*
 * Last entry of each scope's own `block[]` declaration chain - pushi()
 * (decl.c) appends to that chain once per declaration and used to find
 * the end by walking it, which is quadratic in the number of names a
 * single scope declares. Unnoticeable for a function body; the dominant
 * cost of the whole compile for a real single-file amalgamation, whose
 * file scope declares tens of thousands (93% of the time compiling a
 * 30000-name translation unit, measured with gprof).
 */
Extern Tinfo*	blocktail[Sdepth];
Extern Node*	buildadt;
Extern Type*	builtype[Ntype];
Extern int	chks;
/*
 * Set by lex.c's numeric-literal lexer right before returning `Tconst`:
 * true iff the literal just lexed was decimal (no `0x`/`0X` prefix, and
 * not a leading-zero octal one either) - real C's own overflow rule for
 * an unsuffixed integer literal differs by base (decimal escalates to a
 * wider SIGNED type only; octal/hex tries unsigned int first), a
 * distinction only the lexer can make (by the time a Tconst reaches
 * parl.y's own grammar action, only its numeric VALUE survives - see
 * misc.c's litcon(), the one real consumer).
 */
Extern int	constdecimal;
Extern int	needrt;
Extern Node*	curfunc;
Extern Hist*	ehist;
Extern char*	file;
Extern char	flag[256];
Extern ulong	frame;
/*
 * frsize was backend-owned (8/machdep.h: `int frsize;`, mutated by
 * 8/code.c's framesize() - see the port note on framesize() itself,
 * now in misc.c): the running total this port's framesize() adds up.
 */
Extern int	frsize;
Extern Hist*	hist;
Extern int	iline;
Extern int	inbase;
Extern int	incrit;
Extern int	inpar;
Extern char	inverted[];
Extern char*	itab[];
Extern long	line;
/* -fsanitize= columns: the operator of the rule being reduced (parl.y's
 * YYLLOC_DEFAULT), or the node a check points `line` at; 0: unknown */
Extern long	srcposline;
Extern int	srcposcol;
Extern int	keepcpplines;	/* keep each preprocessed line's text (cppline()) */
Extern ulong	maxframe;
Extern int	nerr;
Extern int	newflag;
Extern ulong	nopconv[];
Extern char	not[];
Extern ulong	params;
Extern Type*	parent;
Extern int	privreg;
Extern Node*	rfun[Ntype];
Extern Node*	rnode;
Extern char*	sclass[];
Extern int	setbase;
Extern Node*	sfun[Ntype];
Extern Stats	stats;
Extern ulong	stmp;
Extern String*	strdat;
Extern char	symbol[1024];
Extern int	txtprof;
Extern ulong	typeasgn[];
Extern int	veccnt;
Extern char	wd[Strsize];
Extern Biobuf	ao;
Extern Altrec*	altrec;
/*
 * GNU `__attribute__((weak, alias("x")))` capture (lex.c's scanattr()),
 * consumed - and cleared - by the next declaration to complete
 * (aliasdecl(), decl.c). Every other attribute is still discarded.
 */
Extern char	gnureg[16];	/* pending `__asm__("reg")` variable register pin (lex.c yylex) */
Extern int	constflags;	/* last integer literal: 1 = u/U suffix, 2 = l/L suffix (lex.c, litcon()) */
typedef struct Ldconst Ldconst;
struct Ldconst
{
	double		d;		/* nearest double, for the paths that only know doubles */
	unsigned char	ext[16];	/* the exact x87 extended value (dbl2ext()'s layout) */
};
Extern Ldconst*	ldconsts;	/* every long double literal lexed so far; Tlfconst's value is an index */
Extern int	nldconsts;
Extern int	cstrict;	/* -std=cNN: reject GNU spellings */
Extern int	cver;		/* -std= year: 1989, 1999, 2011, 2017, 2023 */
Extern int	cmode;		/* 1 when compiling a `.c` source: C `float` is 32-bit (TSFLOAT) */
/*
 * C-mode scoped symbol table (symtab.h). Nil in Alef mode. paramscope is
 * set while a C parameter list has opened a csymtab scope that enterblock()
 * will adopt as the function's parameter block instead of entering another.
 */
#include "symtab.h"
Extern Symtab*	csymtab;
Extern int	paramscope;
void	c_symtab_init(void);
void	c_symtab_fini(void);
void	c_bind_typedef(Sym*, Type*);
void	c_bind_object(Sym*, Tinfo*);
void	c_param_bind(Node*);
void	c_param_proto_done(void);
void	c_tag_start_def(Node*);
Sym*	c_tag_scope_def(Sym*);
Extern int	gnuweak;
Extern char	gnualias[128];
typedef struct Alias Alias;
struct Alias
{
	char*	name;		/* the alias's own (public) name */
	char*	target;		/* symbol it is another name for */
	int	weak;
};
Extern Alias*	aliases;
Extern int	naliases;
void	dbl2ext(double, unsigned char*);
Node*	desig(Node*, Node*);
Node*	mergedesig(Node*);
Node*	aliasdecl(int, Sym*, Sym*);
Node*	asmop(String*, Node*, Sym*);
Node*	asmclob(String*);
Node*	asmstmt(String*, Node*);
void	applyasmreg(Node*);
Node*	argptrarray(Type*, Node*, Node*);
Extern Sym*	polyptr;
Extern Sym*	polysig;
Extern Sym*	polysz;
Extern Type*	polyshape;
Extern Node*	swstack;
Extern Node*	blockinits;
Extern int	typedefqual;
Extern Node*	latetemps;	/* cplxtemp()s made by fungen()'s typechk, see cemit_func() */
Extern int	bodytyping;
/*
 * `Type *var = calloc(1, sizeof *var);` - vix/'s own real, pervasive
 * idiom (12 real occurrences: sam.c, text.c, text-io.c, vix-cmds.c,
 * vix-modes.c - a real, unmodified C editor's own preferred
 * "allocate one of myself" style over the equally-valid `sizeof
 * (Type)` spelling). `var`'s own Sym has no real Tinfo at all yet at
 * the point `sizeof *var` is parsed - `ivardecl`'s own `vardecl
 * zinit` shape (parl.y) only ever registers a declarator via
 * `pushdcl()` in the OUTER `nlstmnt` rule's own FINAL action, which
 * doesn't run until well after `zinit` (this declarator's own
 * initializer, `= calloc(...)` here) has already been fully parsed -
 * "undefined variable var" otherwise. Set by `nlstmnt`'s own two
 * LOCAL-declaration rules (`sclass xtname vardecllist ';'`/`Ttuple
 * tname vardecllist ';'`) AND by the GLOBAL `decl: tname vardecllist
 * ';'` rule (parl.y) - a global's own initializer must indeed already
 * be a compile-time constant, but "address of an earlier sibling
 * element in the very same array" (`&arr[i]`, a real, unmodified
 * trigger: vix/vix-modes.c's own self-referencing `Mode vix_modes[]`
 * table) genuinely IS one (a link-time relocation, not a runtime
 * computation) and still needs `arr`'s own Sym resolvable while its
 * initializer is still being parsed, same as the local case - right
 * after the shared base type itself reduces, consumed by `ivardecl`'s
 * own new mid-rule action
 * (its own note there) to register just enough of a TEMPORARY,
 * never-`pushi()`'d Tinfo for `var`'s type to resolve correctly
 * while parsing its own initializer - the real, permanent
 * registration still happens exactly once, unchanged, in the outer
 * rule's own existing final action. Nil whenever this fix doesn't
 * apply (every other `vardecllist` context - global decls, struct
 * members, function parameters, ...) so `ivardecl`'s new mid-rule
 * action is a pure no-op there, identical to before this existed.
 */
Extern Type*	curdecltype;
/*
 * `typedef unsigned short u_short, ushort;` - real C's multi-name
 * `typedef` (musl's own real <sys/types.h>, several of these) - the
 * base type (`ztname`'s own value) has to survive across a WHOLE
 * comma-separated declarator list the same way `curdecltype` already
 * lets an ordinary declaration's own base type survive its own list -
 * a SEPARATE global, not `curdecltype` reused: `ivardecl`'s own mid-
 * rule action (its own note, just above) already keys its behavior
 * off `curdecltype` being set at all, and a typedef declarator list
 * never wants that self-reference machinery running. Set/cleared by
 * `decl`'s own `Tnewtype ztname { curtypedef = $2; } typedeflist ';'`
 * rule, `parl.y`.
 */
Extern Type*	curtypedef;
Extern Dynt*	dynhash[NDYHASH];

/* Synthesized for runtime */
Extern Node*	procnode;
Extern Node*	allocnode;
Extern Node*	challocnode;
Extern Node*	chvallocnode;
Extern Node*	chunallocnode;
Extern Node*	crcvnode;
Extern Node*	csndnode;
Extern Node*	doselect;
Extern Node*	varselect;
Extern Node*	exitnode;
Extern char*	curfile;	/* file the lexer is in (cpp linemarkers) */
Extern Node*	terminatenode;	/* runtime terminate(): end of an Alef main */
Extern Node*	libcexitnode;	/* libc exit(): end of main without the runtime */
Extern Node*	ginode;
Extern Node*	gonode;
Extern Node*	pdonenode;
Extern Node*	pexitnode;
Extern Node*	pforknode;
Extern Node*	parnode;	/* ALEF_par */
Extern Node*	locknode;	/* ALEF_lock */
Extern Node*	unlocknode;	/* ALEF_unlock */
Extern Node*	guardenternode;	/* ALEF_guardenter */
Extern Node*	guardleavenode;	/* ALEF_guardleave */
Extern Node*	selrecv;
Extern Node*	selsend;
Extern Node*	sendnode;
Extern Node*	tasknode;
Extern Node*	unallocnode;
Extern Node*	movenode;
Extern Node*	alefsig;
Extern Node*	checknode;

#define opt(s)		flag[s]

extern char*	treeop[];
extern char*	strtype[];


int	Lconv(Fmt*);
int	VBconv(Fmt*);
Type*	abt(int);
void	addarg(Node*, Node*);
void	adtchk(Node*, Node*);
Node*	adtfunc(Tysym*, Node*);
Type*	aguntype(Node*);
ulong	align(ulong, Type*);
char*	amap(char*);
Node*	an(int, Node*, Node*);
void	applytagtype(Type*, Node*);
void	applytype(Type*, Node*, int);
Node*	argproto(Type*, Node*, Node*);
Type*	at(int, Type*);
Type*	withqual(Type*, int);
Type*	qualbase(Type*, int);
Tinfo*	ati(Type*, char);
Tinfo*	atinfo(Node*, Type*);
Type*	boundtype(Type*, Type*);
Type*	polybuild(Type*, Type*);
void	bstmnt(Node*);
void	buildtype(Node*);

/*
 * C's `unsigned`/`signed`/`short`/`long` declaration specifiers
 * combine in any order and repetition (`short unsigned int` ==
 * `unsigned short int`) - parl.y's own `numspec`/xtname fold them via
 * left recursion into one of these flags each, then resolve the final
 * combination (plus an optional trailing `int`/`char`) to whichever
 * of Alef's own already-fused integer types matches. See numkw()'s
 * own port note (type3.c) for why this exists.
 */
enum
{
	NKunsigned	= 1<<0,
	NKsigned	= 1<<1,
	NKshort		= 1<<2,
	NKlong		= 1<<3,
	NKlonglong	= 1<<4,
	NKqshift	= 8,	/* Tcqual bits folded in by `numspec Tcqual` */
};
int	numkw(int, int);
Type*	numspectype(int, int, int);
void	chani(Type*, Node*);
int	chkchan(Node*, char*);
int	chklval(Node*);
void	compile(const CompilationContext*, char*, char*);
Node*	con(long);
Node*	litcon(long, int);
int	convisnop(Type*, Type*);
void	coverset(Node *n);
void	derivetype(Node*);
void	diag(Node*, char*, ...);
void	doinit(Node*, Type*, Node*, int);
void	globinit(Node*);
Node*	dupn(Node*);
void	dynt(Node*, Node*);
Sym*	enter(char*, int);
Sym*	entertag(char*);
void	enterblock(void);
void	export(const CompilationContext*, Type*);
/*
 * fatal() always ends by calling abort() or exits() (see main.c,
 * not yet ported) - genuinely noreturn, not just conventionally so.
 * Spelled out with the GCC/Clang attribute (both of this project's
 * targets support it, even under -std=c99) rather than C11's
 * _Noreturn, since this project's own code stays C99: this fixes,
 * at the source, every "statement may fall through" false positive
 * at a `default: fatal(...);`-shaped switch case across every file
 * that calls it, instead of papering over each one individually.
 */
void	fatal(char*, ...) __attribute__((noreturn));
void	framesize(Node*);
void	fundecl(const CompilationContext*, Type*, Node*, Node*);
void	fungen(const CompilationContext*, Node*, Node*);
void	funproto(Node*, Node*);
Node*	nestedfunproto(Type*, Sym*, Node*, Node*, Node*);
void	gendata(const CompilationContext*, Node*);
void	gentoplevelasm(const CompilationContext*, String*);
void	queuedata(Node*);
void	init(Node*, Node*);
void	dynt(Node*, Node*);
Node*	invert(Node*);
int	ispow2(int);
int	issend(Node*);
void	iter(Node*, int);
void	kinit(void);
void	leaveblock(void);
void	linehist(char*, int);
void	listcount(Node*, Node**);
Sym*	lookup(char*);
Sym*	ltytosym(Type*);
void	nextistid(Sym*);
void	armtag(Sym*);
Node*	localinit(Node*);
Node*	localdecls(Type*, Node*);
Type*	mkcast(Type*, Node*);
void	mkdynt(Node*, Type*);
Node*	mkprtsym(char*, Node*);
int	mpatof(char*, double*);
void	newalt(void);
void	newtype(Type*, Node*, Node*);
int	nodeconv(Fmt*);
int	notunion(Type*);
int	numsym(char);
void	objfile(const CompilationContext*, char*);
void	outinit(void);
void	packdepend(const CompilationContext*);
void	packmk(ulong, Type*, int);
int	polybox(Node*);
void	polysize(Node*);
void	polyswitch(Node*);
void	polytyp(Node*);
void	polyxerox(Node*);
void	polyvasgn(Node*);
void	prnagun(Type*, int);
void	preamble(Node*);	/* misc.c - see the port note in decl.c */
int	promote(Node*, Node*);
int	protocmp(Node*, Node*);
int	protoconv(Fmt*);
void	ptree(Node*, int);
void	pushdcl(Node*, int);
/*
 * scopeis() (decl.c, not yet ported) has no prototype in the
 * original globl.h either - callable there only because pre-C99
 * implicit-int declarations papered over the mismatch (it's really
 * void). Added here since implicit declarations are a hard error
 * under this project's -std=c99.
 */
void	scopeis(const CompilationContext*, int);
Node*	scopelocals(void);
void	reginit(void);
int	replio(void);
void	rewrite(Node*);
Node*	rtnode(char*, Type*, Type*);
void	selcode(Node*);
void	settype(Type*);
void	sfile(const CompilationContext*, char*);
Node*	simpledecl(Type*, Node*);
Node*	anonbitfield(Type*, Node*);
Node*	namedbitfield(Type*, Node*, Node*);
Type*	builtinvalisttype(void);
Node*	guardsel(Node*, Node**, int);
Node*	guardsite(void);
extern	Node*	guardsites;
int	chkaltcases(Node*);
Type*	complextype(Type*);
int	iscomplex(Type*);
Type*	cplxelem(Type*);
Node*	cplxtemp(Type*);
int	cxconvert(Node*);
int	cxneedconv(Type*, Type*);
void	stmnt(Node*);
Node*	strnode(const CompilationContext*, String*, int);
Node*	strnarrow(String*);
Node*	compoundlit(Type*, Node*);
Node*	imagconst(Type*, double, void*);
Node*	caserange(Node*, Node*, Node*);
Node*	labeladdr(Sym*);
Node*	compgoto(Node*);
void	fillcompgotos(void);
Type*	typeofexpr(Node*);
Type*	autotypemark(void);
int	intconstval(Node*, long*);
enum { StmtExpr = 0x5e1, StmtExprDone = 0x5e2, StmtExprInner = 0x5e3 };	/* OBLOCK.ival of `({ })` */
Type*	autotypeof(Type*, Node*);
Node*	krtype(Type*, Node*);
Node*	bitfieldlist(Type*, Node*);
int	isanonbf(Type*);
void	krapply(Node*, Node*);
void	hoistcompound(Node*);	/* misc.c */
/*
 * Native lowering of Alef's concurrency operators onto libalef (see
 * lowerconc() in misc.c). A proc/task start needs a per-call-site thunk
 * `void thunk(void *block)` that unpacks the argument block and calls
 * the real function; the lowering makes the pending ones IR functions
 * of the function's module (lower.c). Arguments occupy consecutive eight-byte slots of the block
 * (aggregates may span several).
 *
 * `par` arms are similar: `void arm(void *frame)` with the caller's
 * frame pointer so automatics are shared; pending arms are emitted
 * after the function like thunks.
 */
enum { Maxthunkargs = 16 };
typedef struct Thunk Thunk;
struct Thunk
{
	Sym*	sym;			/* the thunk's own symbol */
	Sym*	fn;			/* the function it calls */
	Type*	fnt;			/* its type */
	int	nargs;
	Type*	t[Maxthunkargs];	/* argument types, in order */
	int	slot0[Maxthunkargs];	/* first eight-byte slot of each arg */
	int	nslots;			/* total eight-byte slots in the block */
	Thunk*	next;
};
typedef struct ParArm ParArm;
struct ParArm
{
	Sym*	sym;
	Node*	body;
	ParArm*	next;
};
Extern Thunk*	pendingthunks;
Extern ParArm*	pendingpararms;
void	lowerconc(Node*);
int	refuseconc(const char*, Node*);	/* targets without libalef */
Type*	uinttype(int);			/* unsigned integer of that size */
int	clongkind(int);			/* TCLONG/TCULONG, or TLINT/TLUINT where long == long long */
Type*	sizettype(void);		/* C size_t in this data model */
Node*	stknode(Type*);	/* misc.c - see the port note there */
void	strop(void);
int	tasgninit(Type*, Node*, int);
int	tconv(Fmt*);
Type*	tmcpy(Type*);
void	treeflat(Node*, Node**);
int	tupleasgn(Node*);
void	tupleof(Node*);
int	tyaddr(Node*);
int	tyalloc(Node*);
void	tyalt(Node*);
int	tyassert(Node*);
int	tycall(Node*);
int	tydot(Node*);
int	typechk(Node*, int);
char*	cppline(long);
long	unitline(long, const char*);
int	typecmp(Type*, Type*, int);
int	discardsqual(Type*, Type*);
int	typeconv(Fmt*);
void	typeinit(const CompilationContext*);
void	typerec(Node*, Type*);
ulong	typesig(Type*);
void	typesut(Type*);
int	typeval(ulong*, Type*, Type*);
void	typroc(Node*, Node*);
int	tyrecv(Node*);
int	tysend(Node*);
int	tyunalloc(Node*);
int	tyvasgn(Node*);
void	umap(char*);
void	unsettype(void);
Type*	unshape(Type*);
Node*	vargptr(void);
Type*	walktype(Type*, Node*, int*);
ulong	layoutalign(Type*);
void	relayout(Type*);
extern Type	*lastaggr;
extern int	aggrgen, aggrpacked, aggralign;
extern int	declalign, pendalign, declthread;
/* __attribute__((visibility("..."))) of the declaration being parsed:
 * 0 none, else 1 + Obj6Default/Obj6Hidden/Obj6Protected */
extern int	declvis;
/* __attribute__((constructor)) / ((destructor)) of the declaration being
 * parsed: Declctor | Declddtor bits */
extern int	declctor;
extern int	declinline;	/* `inline` in the declaration being read */
enum {
	Declctor = 1, Decldtor = 2, Declnaked = 4,
	Declregparm = 8		/* regparm(N): N (1 to 3) times this, bits 3 and 4 */
};
void	declattrname(char*);
int	declattr(int, char**, int*, int*);
int	declisnaked(char*);
int	declregparm(char*);
Type*	int128type(int);
int	isi128(Type*);
void	int128init(void);
Node*	i128convert(Node*, Type*);
Node*	i128fixinit(Node*, Type*);
int	takealign(void);
void	applyalign(Node*);
void	warn(Node*, char*, ...);
void	yyerror(const CompilationContext*, char*, ...);
int	yylex(void);
int	inaggrbody(void);
int	yyparse(const CompilationContext*);
void	dupok(void);
int	vcmp(Type*, Type*);
String*	mkstring(char*, ...);
int	isnil(Node*);
int	isnullconst(Node*);
Node*	detuple(Node*);
void	staticassert(Node*, String*);
void	staticassert(Node*, String*);
Node*	genericsel(Node*, Node*);
Node*	offsetofnode(Type*, Node*);
