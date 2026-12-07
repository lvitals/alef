/*
 * Ported from Plan9-Archive/alef sys/src/alef/port/parl.h: shared
 * type/constant declarations for the whole compiler (Node, Type, Sym,
 * ...), used by every file in alef-cc/.
 *
 * Port notes:
 *  - Dropped Inst (a machine instruction, patchable in place) and
 *    Jmps (a stack of Inst* jump targets): both existed only to let
 *    the *native* backends (8/code.c, sugen.c, ...) build and patch
 *    real machine-instruction streams directly. This project's
 *    backend emits C99 instead, which has
 *    no use for either - confirmed by grep across the whole original
 *    tree: outside of misc.c's own (also dropped) pushjmp/popjmp/
 *    pushlab, Jmps/Inst are referenced only from each arch's
 *    sugen.c/code.c/globl.h bookkeeping globals, never from anything
 *    this project ports.
 *  - Target-dependent semantic properties are exposed through
 *    CompilationContext/TargetInfo. Machine-state declarations are not part
 *    of this frontend data-model header.
 */

/* misc constants */
enum
{
	Eof		= -1,
	False		= 0,
	True		= 1,
	Strsize		= 512,
	Chunk		= 512*1024,
	MAXALIGN	= 7,
	NHUNK		= 50000L,
	NADDR		= (1<<0),
	NOUNBOX		= (1<<1),
	Sdepth		= 64,
	NDYHASH		= 32,
	NPHASH		= 32,
	Needed		= 0,
	Made,
};

typedef struct Node	Node;
typedef struct Sym	Sym;
typedef struct Type	Type;
typedef struct Tinfo	Tinfo;
typedef struct String	String;
typedef struct Hist	Hist;
typedef struct Tysym	Tysym;
typedef struct Stats	Stats;
typedef struct Tyrec	Tyrec;
typedef struct Altrec	Altrec;
typedef struct Dynt	Dynt;

struct Stats
{
	int	mem;
	int	nodes;
	int	types;
};

struct Tysym
{
	Sym	*s;
	Type	*t;
};

struct	Hist
{
	Hist*	link;
	char*	name;
	long	line;
	long	offset;
};
#define	HISTSZ	20
#define H	((Hist*)0)

/*
 * Anonymous unions (members reached directly as e.g. n->ival, with
 * no union name in between) are standard from C11 on; this project
 * targets C99 for everything it authors, but GCC/Clang both still
 * accept them under -std=c99 as a (long-standing, harmless) GNU
 * extension - just with a -Wpedantic note, silenced here rather than
 * elsewhere: renaming every access site across the whole compiler
 * (every future ported file included) to go through a named union
 * member is a lot of churn for a warning that doesn't reflect an
 * actual portability risk on the two compilers this project targets.
 */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"

#define BFZERO 255	/* Type.bitw of `T :0;`: close the storage unit */

struct Node
{
	char	type;
	char	islval;
	char	sun;
	char	reg;
	Node*	left;
	Node*	right;
	Node*	vlval;
	union {
		Node*	init;
		Node*	poly;
		Node*	link;
		ulong	atvsafe;
		char	ireg;
	};
	Type*	t;
	Sym*	sym;
	Tinfo*	ti;
	void*	aux;		/* OASM: Asm*, OASMOP: Asmop* */
	ushort	alignreq;	/* declarator ONAME: its __attribute__((aligned(N))) */
	long	srcline;
	union {
		long	pc;
		long	ival;
		/*
		 * A real, pre-existing precision bug found while adding
		 * native-backend float support: `float` here (32-bit) silently
		 * truncated every real C `double` literal/constant-fold result
		 * round-tripped through it, even though every actual COMPUTATION
		 * already used full `double` throughout (lex.c's own mpatof()
		 * into YYSTYPE.fval, parl.y's own token declaration, and tree.c's
		 * own constant-folding locals - all already `double`, just
		 * losing precision on the way INTO and back OUT of this one
		 * field). Same union slot size either way (`long`/`Node*` are
		 * already 8 bytes here), so widening this costs nothing.
		 */
		double	fval;
		Node*	proto;
	};
	/* -fsanitize= (alef-cc/middle/lower.c): what the frontend leaves for
	 * the checks to find */
	int	srccol;		/* column of the construct's operator, 0 unknown */
	uchar	ubmark;		/* Ub* below */
	uchar	ubalign;	/* an access's alignment as log2+1 (packed
				 * member: 1), 0: its type's */
	long	ubbound;	/* Ubindex: the array's element count */
	Type*	ubarray;	/* Ubindex: the array's type */
};

enum
{
	Ubunreachable	= 1,	/* __builtin_unreachable(), folded to 0 */
	Ubctz,			/* the assignment of __builtin_ctz*'s argument */
	Ubclz,			/* same, __builtin_clz* */
	Ubsubscript,		/* the OADD of `a[i]` */
	Ubsubscriptaddr,	/* the same, under `&`: i == n is valid */
	Ubflexarray,		/* a trailing array member: may be flexible */
	Ubindex,		/* the (widened) index of `a[i]`: 0 <= i < ubbound */
	Ubindexaddr,		/* the same, under `&`: 0 <= i <= ubbound */
	Ubmember		/* the OADD of a member's offset: no pointer-overflow
				 * check (clang checks pointer arithmetic, not this) */
};
#define	ZeroN	((Node*)0)

/*
 * GNU extended asm (`__asm__ __volatile__ (template : outputs : inputs
 * : clobbers)`), musl's syscall_arch.h/atomic_arch.h/crt_arch.h. The
 * OASM node's left/right hold the OASMOP chains for outputs/inputs
 * (typechecked as ordinary expressions; an output must be an lvalue);
 * `aux` is this record. Operand numbering (%0, %1, ...) is outputs
 * first, then inputs, exactly as GCC.
 */
typedef struct Asm Asm;
typedef struct Asmop Asmop;
struct Asmop
{
	char*	constraint;	/* "=a", "r", "m", "0", "=&r", ... */
	char*	name;		/* [name] symbolic operand name, or nil */
};
struct Asm
{
	char*	tmpl;
	int	isvolatile;
	int	isbasic;	/* `__asm__("...")`: no operands, no %-substitution */
	int	nout, nin, nclob;
	Node*	op[32];		/* OASMOP nodes: outputs first, then inputs */
	char*	clob[32];	/* "rcx", "memory", "cc", ... */
};

struct String
{
	Node	n;
	int	len;
	int	wide;		/* L"...": wchar_t (4-byte) elements, widecvt() */
	String	*next;
	char	*string;
};

struct Dynt
{
	ulong	sig;
	Type*	t;
	Node*	n;
	Dynt*	hash;
};

/* Storage classes */
enum
{
	Internal = 1,
	External,
	Global,
	Parameter,
	Automatic,
	Argument,
	Private,
	Dfile,			/* Fake for output */
	Adtdeflt,
	Newtype,		/* Fake - always put last */
};

enum
{
	TXXX,
	TLINT,
	TLUINT,
	TINT,
	TUINT,
	TSINT,
	TSUINT,
	TCHAR,
	TFLOAT,
	TIND,
	TCHANNEL,
	TARRAY,
	TAGGREGATE,
	TUNION,
	TFUNC,
	TVOID,
	TADT,
	TPOLY,
	TSCHAR,
	TSFLOAT,	/* C `float`: IEEE single, 4 bytes (only in C mode; Alef's own `float` stays 8-byte TFLOAT) */
	TLFLOAT,	/* C `long double`: x87 80-bit extended in 16 bytes, 16-aligned (C mode only) */
	/*
	 * C `long`/`unsigned long` (C source only) where the data model
	 * makes it narrower than `long long` (alef-z80: 32 bits under a
	 * 64-bit long long). Where both are the same width (LP64) C `long`
	 * stays TLINT/TLUINT, and these never appear. Alef's own `lint` -
	 * and the C spelling `long` in Alef source - is always TLINT.
	 */
	TCLONG,
	TCULONG,
	Ntype,
};

enum
{
	MLINT		= (1<<TLINT),
	MLUINT		= (1<<TLUINT),
	MINT		= (1<<TINT),
	MUINT		= (1<<TUINT),
	MSINT		= (1<<TSINT),
	MSUINT		= (1<<TSUINT),
	MCHAR		= (1<<TCHAR),
	MSCHAR		= (1<<TSCHAR),
	MFLOAT		= (1<<TFLOAT),
	MSFLOAT		= (1<<TSFLOAT),
	MLFLOAT		= (1<<TLFLOAT),
	MIND		= (1<<TIND),
	MCHANNEL	= (1<<TCHANNEL),
	MARRAY		= (1<<TARRAY),
	MAGGREGATE	= (1<<TAGGREGATE),
	MUNION		= (1<<TUNION),
	MFUNC		= (1<<TFUNC),
	MVOID		= (1<<TVOID),
	MADT		= (1<<TADT),
	MPOLY		= (1<<TPOLY),
	MCLONG		= (1<<TCLONG),
	MCULONG		= (1<<TCULONG),

	MARITH		= (MLINT|MLUINT|MINT|MUINT|MSINT|MSUINT|MCHAR|MSCHAR|MFLOAT|MSFLOAT|MLFLOAT|MCLONG|MCULONG),
	MUNSIGNED	= (MCHAR|MLUINT|MUINT|MSUINT|MIND|MCULONG),
	MBOOL		= (MARITH|MIND),
	MSCALAR		= (MARITH|MIND),
	MINCDEC		= (MLINT|MLUINT|MINT|MUINT|MSINT|MSUINT|MCHAR|MSCHAR|MIND|MFLOAT|MSFLOAT|MLFLOAT|MCLONG|MCULONG),
	MCOMPLEX	= (MADT|MUNION|MAGGREGATE|MPOLY),
	MINTEGRAL	= (MLINT|MLUINT|MINT|MUINT|MSINT|MSUINT|MCHAR|MSCHAR|MCLONG|MCULONG),
	/*
	 * What an explicit cast may convert to/from a pointer - real C
	 * allows ANY integer type here (`(void*)(size_t)fn`, lapi.c's own
	 * lua_topointer(), size_t/`unsigned long` == TLUINT - the exact
	 * real-world case that found this gap: only `int`/`unsigned int`
	 * were allowed before, not `long`/`short`/`char`), never a float
	 * (real C itself doesn't permit a direct float-to-pointer cast
	 * either) - MINTEGRAL, not MARITH, is the right set to reuse here.
	 */
	MCONVIND	= (MINTEGRAL|MIND),
};

enum
{
	OADD,
	OSUB,
	OMUL,
	OMOD,
	ODIV,
	OIND,
	OCAST,
	OADDR,
	OASGN,
	OARRAY,
	OCALL,
	OCAND,
	OCASE,
	OCONST,
	OCONV,
	OCOR,
	ODOT,
	OELSE,
	OEQ,
	OFOR,
	OFUNC,
	OGEQ,
	OGT,
	OIF,
	OLAND,
	OLEQ,
	OLIST,
	OLOR,
	OLSH,
	OLT,
	OAGDECL,
	ONAME,
	ONEQ,
	ONOT,
	OPAR,
	ORECV,
	ORET,
	ORSH,
	OSEND,
	OSTORAGE,
	OSWITCH,
	OUNDECL,
	OWHILE,
	OXOR,
	OPROTO,
	OVARARG,
	ODEFAULT,
	OCONT,
	OBREAK,
	OREGISTER,
	OINDREG,
	OARSH,
	OALSH,
	OJMP,
	OLO,
	OHI,
	OLOS,
	OHIS,
	ODWHILE,
	OPROCESS,
	OTASK,
	OSETDECL,
	OADDEQ,
	OSUBEQ,
	OMULEQ,
	ODIVEQ,
	OMODEQ,
	ORSHEQ,
	OLSHEQ,
	OANDEQ,
	OOREQ,
	OXOREQ,
	OTYPE,
	OGOTO,
	OLABEL,
	OPINC,
	OPDEC,
	OEINC,
	OEDEC,
	OADTDECL,
	OADTARG,
	OSELECT,
	OALLOC,
	OCSND,
	OCRCV,
	OILIST,
	OINDEX,
	OUALLOC,
	OCHECK,
	ORAISE,
	ORESCUE,
	OTCHKED,
	OBLOCK,
	OLBLOCK,
	OBECOME,
	OITER,
	OXEROX,
	OVASGN,
	/*
	 * C's va_start/va_arg/va_end/va_copy - real compiler magic (they
	 * read argument registers/stack in an ABI-specific way no plain
	 * function call can - see include/cshim/stdarg.h's own header),
	 * modeled as their own opcodes - the same shape sizeof() (see
	 * OSTORAGE just above) already uses for "an operator whose
	 * operand can be a type, not just a value" - specifically so
	 * cemit.c can emit them verbatim into the generated C and let
	 * the real, final gcc/clang's own real <stdarg.h> give them
	 * their real meaning, instead of this port's codegen trying (and
	 * failing) to implement ABI-specific register/stack reading
	 * itself. See the current implementation's "C: compatibilidade" section.
	 */
	OVASTART,
	OVAARG,
	OVAEND,
	OVACOPY,
	OCOMMA,
	OCOND,
	OASM,		/* GNU extended asm statement: see struct Asm */
	OASMOP,		/* one asm operand: left = expr, aux = Asmop */
	OBITF,		/* a bitfield member: left = its storage word (an lvalue of the unit type), aux = the member Type (bitw/bitpos) */
	OVLA,		/* C99 VLA alloca: left = element-count expr, right = ONAME of the VLA local */
	Nrops,
};

struct Type
{
	uchar	type;
	uchar	poly;
	uchar	align;
	uchar	class;
	uchar	bitw;		/* struct member: bitfield width in bits (0: an ordinary member; BFZERO: `T :0;`) */
	uchar	bitpos;		/* ... and its LSB position inside the storage unit at `offset` */
	uchar	packed;		/* aggr/union: __attribute__((packed)) (type3.c relayout()) */
	uchar	tls;		/* a __thread/_Thread_local variable's type (decl.c applyalign()) */
	ushort	alignreq;	/* requested alignment: _Alignas / __attribute__((aligned(N))) */
	Sym*	tag;
	Sym*	sym;
	Type*	member;
	Type*	variant;
	Type*	param;
	Type*	next;
	Type*	subst;
	int	size;
	int	offset;
	union {
		int	nbuf;
		Node*	proto;
		Node*	dcltree;
	};
	/*
	 * Set only by type3.c's tmcpy() (never by the parser/typechecker
	 * proper): agunshape()'s ONAME case reuses `tag` on a member's
	 * own type-copy to hold that MEMBER's field name instead of the
	 * type's own tag (walktype()'s `.field` lookup matches on exactly
	 * that overwritten `tag`, by original Plan9 alef design - see its
	 * own port note in type3.c) - which loses the copied-from type's
	 * real tag for anything that still needs it afterwards. This
	 * project's C99 backend does (cemit.c's blobtype()/cdeclptr(): two
	 * references to the "same" tagged aggr/adt/union - one direct, one
	 * through a struct member - must still produce ONE C type, or a
	 * plain `a = &b;` between them fails to compile as an
	 * incompatible-pointer-type error - confirmed for real on Lua's
	 * own lstring.c, `stringtable strt;` member vs `stringtable *tb;`
	 * local). tmcpy() copies the ORIGINAL tag in here before
	 * agunshape() gets a chance to overwrite `tag` itself, so it
	 * survives untouched; nil on any Type that was never copied by
	 * tmcpy() (walktype()/tydot() never read this field, so their
	 * member-name semantics for `tag` are entirely unaffected).
	 * Deliberately the LAST field: several hand-written Type literals
	 * elsewhere (tests/unit/test_misc.c) positionally initialize a prefix
	 * of this struct's fields - appending here, rather than next to
	 * `tag` where it conceptually belongs, keeps every one of those
	 * initializer lists valid (C zero-fills the rest, same as today).
	 */
	Sym*	origtag;
	int	nelem;		/* TARRAY: declared element count (to re-size once an incomplete element type is completed) */
	uchar	qual;		/* Qconst|Qvolatile|Qrestrict on this type node */
	uchar	isbool;		/* C99 _Bool: storage is TCHAR, but ISO 6.3.1.2
				 * converts any scalar via "compare unequal to 0"
				 * (not a raw byte truncate). Set by the Tbool
				 * xtname alternative; copied by withqual/tmcpy. */
	uchar	longlong;	/* C `long long`: same type as `long` (TLINT/
				 * TLUINT), kept only to be named as written */
};
#define ZeroT	((Type*)0)

/* C type-qualifier bits on Type.qual (and packed into sclass's clas value). */
enum
{
	Qconst		= 1,
	Qvolatile	= 2,
	Qrestrict	= 4,
	Qatomic		= 8,	/* C11 _Atomic: RMW operators lowered to atomics (type.c) */
	Qmask		= 15,
	QInClass	= 8,	/* sclass packs quals in bits above the storage class */
};

#pragma GCC diagnostic pop

struct Tinfo
{
	Type*	t;
	Node*	init;
	long	offset;
	Tinfo*	next;
	Tinfo*	dcllist;
	Sym*	s;
	int	block;
	int	class;
	char	ref;
	/* atinfo()'s own note (decl.c) has the full story: a TEMPORARY
	 * registration ivardecl's own mid-rule action (parl.y) pushes so
	 * a declarator's own initializer can see itself or an earlier
	 * sibling in the same comma-list - never pushed onto block[Scope]
	 * (pushi()), so scopelocals()/leaveblock() never see it at all;
	 * atinfo()'s own redeclaration check skips over it instead of
	 * diagnosing a same-block conflict. */
	char	istemp;
	char*	asmreg;		/* `register T v __asm__("r10")`: the pinned register's name, or nil */
};

struct Altrec
{
	Tyrec*	r;
	Altrec*	prev;
};

struct Tyrec
{
	Type*	rcv;
	Type*	vch;
	Tyrec*	next;
};

enum
{
	Hashsize = 128,
};

struct Sym
{
	char*	name;
	int	lexval;
	Sym*	hash;
	Type*	ltype;
	Tinfo*	instance;
	int	sval;
	int	slot;
};

#define ZeroS	((Sym*)0)

#include "../../target/compilation_context.h"
