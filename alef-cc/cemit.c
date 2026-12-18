/*
 * This file does not exist in Plan9-Archive/alef. It is this port's
 * Phase 2 deliverable: the actual C99 text emitter behind
 * codegen_c.c's gendata()/fungen()/objfile()/sfile() hooks (each
 * native architecture's own code.c/sugen.c/output.c did the
 * equivalent job, emitting Inst records instead of C text - see the
 * notes in codegen_c.c and parl.h for why none of that carries over).
 *
 * Central design decision, made once here rather than re-justified at
 * every call site below: by the time fungen()/gendata() call into
 * this file, type.c/type2.c/type3.c/decl.c/func.c have ALREADY
 * resolved every structured access - array indexing, `.`/`->` member
 * access on aggr/adt/union, adt method dispatch - into raw pointer
 * arithmetic over byte offsets (confirmed empirically: `alefc -d t`
 * dumps the post-typecheck tree via ptree(), and e.g. `v->n` for an
 * adt member at offset 0 comes out as a plain OIND(v), `v->data[i]`
 * as `*(int*)((byte*)v + 4 + i*4)`). Nothing above this file has any
 * notion of C struct member names left to preserve. So aggr/adt/union
 * types are emitted as opaque, fixed-size byte blobs
 * (`typedef struct { unsigned char b[N]; } Name;`, N = Type->size,
 * already computed by buildtype()) rather than as real C structs with
 * named fields - the AST's own arithmetic already assumes exactly
 * this layout, and reproducing named-field structs would risk a
 * padding/alignment mismatch against sizes buildtype() computed
 * assuming its own alignment rules, not the C compiler's.
 *
 * Known, deliberately out of scope for this first pass (documented,
 * not silently wrong): `par` (Parallel Execution), guarded blocks
 * (QLock sugar), `become`, `xerox`, receiving/sending a complex
 * (aggr/adt/union/poly) type directly over a channel, and static
 * (load-time) initializers for global variables with an initializer
 * more complex than a scalar constant. None of the samples/ programs
 * exercise these; each is flagged at the point it would matter instead of
 * miscompiling silently.
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include <stdio.h>
#include <string.h>
#include "frontend/parl.h"
#include "y.tab.h"
#define Extern extern
#include "frontend/globl.h"
#include "cemit.h"

static FILE	*tout;	/* typedefs (aggr/adt/union blobs), emitted first */
static void	cmethodproto(Node*);
static char	*cfnparams(Type*);
static void	completepointee(Type*);
static char	*tbuf;
static size_t	tbufsz;

/* typed memory accessors (accessid()), emitted after tout: they need
 * its types, and everything in fout uses them */
static FILE	*hout;
static char	*hbuf;
static size_t	hbufsz;

static int	accessid(Type*);
static int	acctype(Type*);
static FILE	*fout;	/* globals + function bodies, in declaration order */
static char	*fbuf;
static size_t	fbufsz;

/* proc/task trampolines (cproccall()), emitted last: each one calls
 * its target function directly by name, so it needs that function
 * already defined/declared - true of everything in fout, emitted
 * right before this in the final file, never true of anything in
 * tout (see cemit_finish()). */
static FILE	*pout;
static char	*pbuf;
static size_t	pbufsz;

enum
{
	/*
	 * Upper bound on how many flattened arguments cproccall() ever
	 * buffers for one `proc`/`task` call site (2 synthetic - the
	 * target function's address, the native backends' now-unused
	 * frame size, see typroc()'s port note - plus however many real
	 * arguments the call passes). Generous, not exact: a call with
	 * more real arguments than this still compiles (cproccall()
	 * falls back to an explicit TODO comment instead of an
	 * out-of-bounds write - see its own use of Maxproccallargs
	 * below), it just doesn't get the trampoline lowering.
	 */
	Maxproccallargs	= 32,
};

typedef struct Seen Seen;
struct Seen
{
	int	size;
	Sym	*tag;		/* nil for an anonymous/promoted-member blob */
	char	*name;
	int	complete;	/* body already emitted? (tag-keyed only -
				 * an anonymous blob's typedef always
				 * carries its own body in one shot) */
	int	anon;		/* name is an untagged __alef_blobN */
	Seen	*next;
};
static Seen	*seentypes;

static Seen*
seenbysize(int size)
{
	Seen *s;

	for(s = seentypes; s; s = s->next)
		if(s->size == size)
			return s;
	return nil;
}

/*
 * An untagged type (the polymorphic fat pointer, a promoted member)
 * reuses only an untagged blob of its size: matching by size alone
 * could hand it some tagged struct's name (`__alef_agg_A7` for a Poly
 * once a 16-byte aggr exists), a C type distinct from the
 * `__alef_blob16` the same value was declared with elsewhere.
 */
static Seen*
seenanon(int size)
{
	Seen *s;

	for(s = seentypes; s; s = s->next)
		if(s->size == size && s->anon)
			return s;
	return nil;
}

static Seen*
seenbytag(Sym *tag)
{
	Seen *s;

	if(tag == nil)
		return nil;
	for(s = seentypes; s; s = s->next)
		if(s->tag == tag)
			return s;
	return nil;
}
static int	tmpcount;

/*
 * type.c lowers the GCC __atomic_ and __sync_ builtins to __alef_atomic_
 * helper calls (seq_cst, the object size as the last argument). The
 * generated C defines them over the host compiler's own builtins; built
 * again by alefc itself they come from the Alef libc/runtime instead.
 */
static int	needatomic;
/*
 * __int128 (type.c lowers its operators to __alef_i128_* calls): one C
 * type for both signednesses, and the helpers over the host compiler's
 * own __int128; built again by alefc they come from the Alef libc or
 * libalefrt (libc/src/stdlib/alef_int128.c).
 */
static int	needi128;
static char	i128prelude[] =
	"typedef struct { unsigned long long lo, hi; } __alef_i128;\n"
	"#if (defined(__GNUC__) || defined(__clang__)) && defined(__SIZEOF_INT128__) && !defined(__alefc__)\n"
	"typedef unsigned __int128 __alef_u128_t;\n"
	"typedef __int128 __alef_s128_t;\n"
	"static inline __alef_u128_t __alef_i128_get(__alef_i128 a) { __alef_u128_t v; memcpy(&v, &a, 16); return v; }\n"
	"static inline __alef_i128 __alef_i128_put(__alef_u128_t v) { __alef_i128 a; memcpy(&a, &v, 16); return a; }\n"
	"#define ALEF_I128_OP(f, e) static inline __alef_i128 f(__alef_i128 x, __alef_i128 y) \\\n"
	"\t{ __alef_u128_t a = __alef_i128_get(x), b = __alef_i128_get(y); (void)a; (void)b; return __alef_i128_put(e); }\n"
	"ALEF_I128_OP(__alef_i128_add, a + b)\n"
	"ALEF_I128_OP(__alef_i128_sub, a - b)\n"
	"ALEF_I128_OP(__alef_i128_mul, a * b)\n"
	"ALEF_I128_OP(__alef_i128_and, a & b)\n"
	"ALEF_I128_OP(__alef_i128_or, a | b)\n"
	"ALEF_I128_OP(__alef_i128_xor, a ^ b)\n"
	"ALEF_I128_OP(__alef_i128_divu, a / b)\n"
	"ALEF_I128_OP(__alef_i128_modu, a % b)\n"
	"ALEF_I128_OP(__alef_i128_divs, (__alef_u128_t)((__alef_s128_t)a / (__alef_s128_t)b))\n"
	"ALEF_I128_OP(__alef_i128_mods, (__alef_u128_t)((__alef_s128_t)a % (__alef_s128_t)b))\n"
	"static inline __alef_i128 __alef_i128_shl(__alef_i128 x, int n) { return __alef_i128_put(__alef_i128_get(x) << (n & 127)); }\n"
	"static inline __alef_i128 __alef_i128_shr(__alef_i128 x, int n) { return __alef_i128_put(__alef_i128_get(x) >> (n & 127)); }\n"
	"static inline __alef_i128 __alef_i128_sar(__alef_i128 x, int n) { return __alef_i128_put((__alef_u128_t)((__alef_s128_t)__alef_i128_get(x) >> (n & 127))); }\n"
	"static inline int __alef_i128_cmpu(__alef_i128 x, __alef_i128 y) { __alef_u128_t a = __alef_i128_get(x), b = __alef_i128_get(y); return a < b ? -1 : a > b; }\n"
	"static inline int __alef_i128_cmps(__alef_i128 x, __alef_i128 y) { __alef_s128_t a = __alef_i128_get(x), b = __alef_i128_get(y); return a < b ? -1 : a > b; }\n"
	"static inline int __alef_i128_nz(__alef_i128 x) { return __alef_i128_get(x) != 0; }\n"
	"static inline __alef_i128 __alef_i128_froms(long long v) { return __alef_i128_put((__alef_u128_t)(__alef_s128_t)v); }\n"
	"static inline __alef_i128 __alef_i128_fromu(unsigned long long v) { return __alef_i128_put(v); }\n"
	"static inline double __alef_i128_tof(__alef_i128 x) { return (double)(__alef_s128_t)__alef_i128_get(x); }\n"
	"static inline double __alef_i128_utof(__alef_i128 x) { return (double)__alef_i128_get(x); }\n"
	"static inline __alef_i128 __alef_i128_fromf(double d) { return __alef_i128_put((__alef_u128_t)(__alef_s128_t)d); }\n"
	"static inline __alef_i128 __alef_i128_ufromf(double d) { return __alef_i128_put((__alef_u128_t)d); }\n"
	"#else\n"
	"__alef_i128 __alef_i128_add(__alef_i128, __alef_i128);\n"
	"__alef_i128 __alef_i128_sub(__alef_i128, __alef_i128);\n"
	"__alef_i128 __alef_i128_mul(__alef_i128, __alef_i128);\n"
	"__alef_i128 __alef_i128_and(__alef_i128, __alef_i128);\n"
	"__alef_i128 __alef_i128_or(__alef_i128, __alef_i128);\n"
	"__alef_i128 __alef_i128_xor(__alef_i128, __alef_i128);\n"
	"__alef_i128 __alef_i128_divu(__alef_i128, __alef_i128);\n"
	"__alef_i128 __alef_i128_modu(__alef_i128, __alef_i128);\n"
	"__alef_i128 __alef_i128_divs(__alef_i128, __alef_i128);\n"
	"__alef_i128 __alef_i128_mods(__alef_i128, __alef_i128);\n"
	"__alef_i128 __alef_i128_shl(__alef_i128, int);\n"
	"__alef_i128 __alef_i128_shr(__alef_i128, int);\n"
	"__alef_i128 __alef_i128_sar(__alef_i128, int);\n"
	"int __alef_i128_cmpu(__alef_i128, __alef_i128);\n"
	"int __alef_i128_cmps(__alef_i128, __alef_i128);\n"
	"int __alef_i128_nz(__alef_i128);\n"
	"__alef_i128 __alef_i128_froms(long long);\n"
	"__alef_i128 __alef_i128_fromu(unsigned long long);\n"
	"double __alef_i128_tof(__alef_i128);\n"
	"double __alef_i128_utof(__alef_i128);\n"
	"__alef_i128 __alef_i128_fromf(double);\n"
	"__alef_i128 __alef_i128_ufromf(double);\n"
	"#endif\n\n";
static char	atomicprelude[] =
	"#include <stdint.h>\n"
	"#if (defined(__GNUC__) || defined(__clang__)) && !defined(__alefc__)\n"
	"#define ALEF_ATOMIC_SIZES(X) \\\n"
	"\tswitch(size) { case 1: X(uint8_t); case 2: X(uint16_t); case 4: X(uint32_t); default: X(uint64_t); }\n"
	"static inline uint64_t __alef_atomic_load(volatile void *p, int size)\n"
	"{\n#define L(T) return __atomic_load_n((volatile T*)p, __ATOMIC_SEQ_CST)\n"
	"\tALEF_ATOMIC_SIZES(L)\n#undef L\n}\n"
	"static inline void __alef_atomic_store(volatile void *p, uint64_t v, int size)\n"
	"{\n#define S(T) __atomic_store_n((volatile T*)p, (T)v, __ATOMIC_SEQ_CST); return\n"
	"\tALEF_ATOMIC_SIZES(S)\n#undef S\n}\n"
	"static inline uint64_t __alef_atomic_xchg(volatile void *p, uint64_t v, int size)\n"
	"{\n#define X_(T) return __atomic_exchange_n((volatile T*)p, (T)v, __ATOMIC_SEQ_CST)\n"
	"\tALEF_ATOMIC_SIZES(X_)\n#undef X_\n}\n"
	"static inline int __alef_atomic_cas(volatile void *p, void *e, uint64_t v, int size)\n"
	"{\n#define C(T) return __atomic_compare_exchange_n((volatile T*)p, (T*)e, (T)v, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)\n"
	"\tALEF_ATOMIC_SIZES(C)\n#undef C\n}\n"
	"static inline uint64_t __alef_atomic_fetch(volatile void *p, uint64_t v, int op, int size)\n"
	"{\n#define F(T) switch(op) { \\\n"
	"\tcase 0: return __atomic_fetch_add((volatile T*)p, (T)v, __ATOMIC_SEQ_CST); \\\n"
	"\tcase 1: return __atomic_fetch_sub((volatile T*)p, (T)v, __ATOMIC_SEQ_CST); \\\n"
	"\tcase 2: return __atomic_fetch_and((volatile T*)p, (T)v, __ATOMIC_SEQ_CST); \\\n"
	"\tcase 3: return __atomic_fetch_or((volatile T*)p, (T)v, __ATOMIC_SEQ_CST); \\\n"
	"\tcase 4: return __atomic_fetch_xor((volatile T*)p, (T)v, __ATOMIC_SEQ_CST); \\\n"
	"\tdefault: return __atomic_fetch_nand((volatile T*)p, (T)v, __ATOMIC_SEQ_CST); }\n"
	"\tALEF_ATOMIC_SIZES(F)\n#undef F\n}\n"
	"static inline void __alef_atomic_fence(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }\n"
	"#else\n"
	"uint64_t __alef_atomic_load(volatile void*, int);\n"
	"void __alef_atomic_store(volatile void*, uint64_t, int);\n"
	"uint64_t __alef_atomic_xchg(volatile void*, uint64_t, int);\n"
	"int __alef_atomic_cas(volatile void*, void*, uint64_t, int);\n"
	"uint64_t __alef_atomic_fetch(volatile void*, uint64_t, int, int);\n"
	"void __alef_atomic_fence(void);\n"
	"#endif\n\n";
static int	labcount;
static char	*currescue;	/* nearest rescue label seen so far, this function */

void
cemit_init(void)
{
	/* Idempotent: codegen_c.c's strop() (the "per-compilation-unit
	 * backend setup" hook, matching each native backend's own) only
	 * runs after the *whole* file's decllist has been parsed (see
	 * parl.y's `prog` rule), by which point every gendata()/fungen()
	 * call for this file has already happened - too late to open the
	 * output buffers here. cemit_global()/cemit_func() call this
	 * themselves before their first use instead; strop() calling it
	 * too, redundantly, costs nothing. */
	if(fout != nil)
		return;
	tout = open_memstream(&tbuf, &tbufsz);
	hout = open_memstream(&hbuf, &hbufsz);
	fout = open_memstream(&fbuf, &fbufsz);
	pout = open_memstream(&pbuf, &pbufsz);
}

/*
 * Alef identifiers are already valid C identifiers (lex.c only lets
 * letters/digits/_ start/continue one) with one synthesized
 * exception: decl.c's strnode() names every string literal ".sN" -
 * `.` isn't a valid C identifier character. adt method names
 * (Typename_method, from decl.c's adtfunc()) are already mangled to
 * plain C identifiers by the frontend itself, nothing to do there.
 */
static char*
csym(char *name)
{
	if(name[0] == '.')
		return smprint("__alefstr%s", name+2);
	return name;
}

static char*	ctypename(Type*);

/*
 * Keyed by *size* first, not by tag name or Type* identity, and with
 * no attempt to keep each Alef type name as its own distinct C type:
 * unnamed-member promotion (type3.c's agunshape()/tmcpy(), see
 * samples/04_aggr.l's Circle containing an unnamed Point, or Line's
 * two *named* Point members) copies a named type's Type struct -
 * sometimes retagging the copy with a *member*'s name instead of the
 * original type name, sometimes leaving it untagged - so the "same"
 * 8-byte Point can reach here under three or more different
 * identities, needing size-based lookup as a fallback to unify them
 * into one C type regardless of tag.
 *
 * Real, DIFFERENT, unrelated tagged types the same size, though, must
 * NOT be merged this way - checked size-first-then-tag once, that
 * silently gave two distinct structs (say, real C's `struct A { void
 * *p; };` and `struct B { void *q; };`, both one pointer wide) the
 * exact same generated C type the first time either was rendered,
 * making a plain `struct B b; struct A *a; a = &b;`-shaped mismatch
 * (their own real C types, genuinely incompatible) silently compile
 * as if they were interchangeable - confirmed for real once two of
 * Lua's own same-size structs collided this way. A real tag, so, is
 * checked FIRST now: it can only ever match a Seen entry for that
 * *exact* tag (put there by an earlier reference to the same tag,
 * pointer or value - never a coincidentally-same-size, unrelated
 * one), and only an ANONYMOUS/untagged type - which promotion's own
 * copying is the only thing that ever produces - falls back to the
 * size-keyed lookup at all.
 *
 * Critically, when a tag IS found this way, this also completes a
 * Seen entry cdeclptr() (below) already forward-declared for a bare
 * `Tag *` pointer reference, if one came first (`seenbytag()`):
 * completing that FORWARD-declared `struct __alef_agg_TAG` in place
 * with a real body here, rather than emitting an unrelated second
 * type, is what keeps `&valueOfTagType` assignable to a `Tag
 * *`-declared variable - confirmed regressing real C (`struct Holder
 * h; struct Holder *hp; hp = &h;` - both sides must be the *same* C
 * type) without this reuse.
 */
static char*
blobtype(Type *t)
{
	Seen *s;
	char *name;
	int size;
	Sym *tag;

	/* See parl.h's own note on `origtag`: a member reached through
	 * agunshape()'s copy has `tag` overwritten with its OWN field
	 * name - `origtag`, when set, is the type's real tag and takes
	 * priority so this member and a direct, non-member reference to
	 * the same tagged type still resolve to one C type below. */
	tag = t->origtag ? t->origtag : t->tag;

	size = t->size;
	if(size <= 0)
		size = 1; /* C forbids a zero-length array member; the
			   * smallest real one stands in for an empty
			   * aggr/adt/union (buildtype() itself already
			   * allows size 0 there). */

	if(tag) {
		s = seenbytag(tag);
		if(s == nil) {
			s = seenbysize(size);
			/* A real, different tag already claims this size -
			 * NOT safe to merge (Inner/Outer's own case, above).
			 * An untagged (pure blob/promoted) match, though, has
			 * no identity of its own to protect - safe to adopt,
			 * and claiming it (rather than leaving it nil) keeps
			 * a LATER, unrelated third tag of the same size from
			 * also adopting it once this one already has. */
			if(s && s->tag != nil)
				s = nil;
			else if(s)
				s->tag = tag;
		}
	} else
		s = seenanon(size);
	if(s) {
		if(!s->complete) {
			fprintf(tout, "struct %s { unsigned char b[%d]; };\n", s->name, size);
			s->complete = 1;
		}
		return s->name;
	}

	if(tag) {
		name = smprint("__alef_agg_%s", tag->name);
		fprintf(tout, "typedef struct %s %s;\n", name, name);
		fprintf(tout, "struct %s { unsigned char b[%d]; };\n", name, size);
	} else {
		name = smprint("__alef_blob%d", size);
		fprintf(tout, "typedef struct { unsigned char b[%d]; } %s;\n", size, name);
	}

	s = malloc(sizeof(Seen));
	s->size = size;
	s->tag = tag;
	s->name = name;
	s->complete = 1;
	s->anon = tag == nil;
	s->next = seentypes;
	seentypes = s;
	return name;
}

/*
 * C spelling for "pointer to the aggr/adt/union tagged `tag`",
 * *without* requiring the real body yet - see ctypeptr()'s/
 * cdeclptr()'s own header for why a pointer declarator can skip
 * straight to this. `typedef struct __alef_agg_X __alef_agg_X;`
 * (forward-declared; body deliberately left for blobtype() (above)
 * to give it, the first time some OTHER reference actually needs to
 * dereference-by-value through this same tag - completely legal C,
 * same as any forward-declared struct pointer used opaquely) needs
 * no size at all, unlike blobtype()'s own fully-defined blobs, so
 * it's exactly as valid to declare before OR after the real
 * aggr/adt/union it stands in for is fully known. Shares blobtype()'s
 * own Seen registry (seenbytag()) so whichever of the two runs first
 * for a given tag - an early opaque pointer reference, or an early
 * by-value one - the other reuses the same name instead of emitting
 * a second, incompatible type for it.
 */
static char*
opaquetype(Sym *tag)
{
	Seen *s;
	char *name;

	s = seenbytag(tag);
	if(s)
		return s->name;

	name = smprint("__alef_agg_%s", tag->name);
	fprintf(tout, "typedef struct %s %s;\n", name, name);

	s = malloc(sizeof(Seen));
	s->size = -1;
	s->tag = tag;
	s->name = name;
	s->complete = 0;
	s->anon = 0;
	s->next = seentypes;
	seentypes = s;
	return name;
}

/*
 * `p++` on a pointer to an aggregate the unit only ever named through
 * pointers: C needs the pointee complete to step it. blobtype() emits
 * (or completes) its sized body in tout. regaux.l's `Relist *p; p++`.
 */
static void
completepointee(Type *t)
{
	if(t == nil || t->type != TIND || t->next == nil)
		return;
	t = t->next;
	if(t->type == TAGGREGATE || t->type == TADT || t->type == TUNION)
		blobtype(t);
}

/*
 * "pointer to t", spelled correctly in C - the one thing plain string
 * concatenation (`ctypename(t) + "*"`, tried first here and at every
 * call site below) gets wrong whenever t is, or bottoms out through
 * any number of TIND levels at, a function type: C's own `T(*)()`
 * spelling for "pointer to function returning T" already puts its
 * one `*` *inside* the parens, so appending another `*` *after* the
 * whole string (`T(*)()*`) is never valid C - confirmed hitting this
 * for real compiling Lua's own `lua_Alloc frealloc;`-shaped struct
 * member (a typedef'd function-pointer field: aggr/adt members are
 * always accessed through a `*(MemberType*)&blob`-style cast - see
 * this file's own header on why - which needs "pointer to
 * MemberType" exactly, and MemberType here already IS one pointer to
 * a function). The extra star, in that case, belongs inside the same
 * parens as the function-pointer's own - "pointer to pointer to
 * function" is `T(**)()`, not `T(*)()*` - so every level of TIND
 * between t and a bottomed-out TFUNC (there's almost never more than
 * one in practice, but nothing here assumes that) collapses into one
 * more `*` inside those parens, counting from 1 for the pointer this
 * function itself is adding.
 *
 * Every caller here needs a real, DEREFERENCEABLE type - each one
 * casts the result and immediately dereferences it (`*(%s)(...)`) to
 * read or write the pointee's actual value (ctuplezip(), cexpr()'s
 * ONAME-reinterpret and OIND cases) - so an aggr/adt/union pointee
 * always goes through blobtype() (ctypename()'s own TAGGREGATE/
 * TUNION/TADT case) for a real, complete, sized type, same as
 * before this function existed. cdeclptr() (below), not this one, is
 * for a pointer that's merely being *declared* (a variable/parameter/
 * return type, never dereferenced through its OWN declared C type -
 * see its own header for why that distinction matters).
 */
/* Is t a pointer (to pointer ...) to a function? */
static int
isfnptr(Type *t)
{
	if(t == nil || t->type != TIND)
		return 0;
	while(t->type == TIND)
		t = t->next;
	return t->type == TFUNC;
}

static char*
ctypeptr(Type *t)
{
	int stars;
	Type *p, *elem;
	char buf[16], *b, *dims;
	int dn;

	stars = 1;
	for(p = t; p->type == TIND; p = p->next)
		stars++;
	if(p->type == TFUNC) {
		b = buf;
		while(stars-- > 0)
			*b++ = '*';
		*b = '\0';
		return smprint("%s(%s)(%s)", ctypename(p->next), buf, cfnparams(p));
	}
	/*
	 * Pointer to an array (t itself an array - stars still 1, no
	 * leading TIND to peel): a real array-to-pointer decay, same
	 * rule C itself already applies to a plain, uncast array
	 * variable - "pointer to t's element type" (t->next), needed
	 * here because indexing one dimension of a multi-dimensional
	 * array MEMBER (Lua's own `TString **p = G(L)->strcache[i];`,
	 * lstring.c - strcache a real `TString
	 * *[STRCACHE_N][STRCACHE_M]`) casts the member's whole address
	 * to exactly this decayed shape before this file's own
	 * pointer-arithmetic codegen (cbinop()'s OADD case, applying
	 * `+i`) ever runs.
	 *
	 * `ctypename(t->next)+"*"` alone (correct, and *kept*, when
	 * t->next is a plain scalar/pointer/aggregate - one real
	 * dimension, one real star) breaks once t->next is ITSELF
	 * another array (t has two or more real dimensions):
	 * ctypename()'s own TARRAY case would recurse into ANOTHER
	 * ctypeptr() call and add yet another stray `*` per remaining
	 * dimension instead of C's own required `ElemType (*)[M]`
	 * bracket group (confirmed: a real 2D array member came out as
	 * `int****` instead of `int*(*)[2]` - four stars, not one
	 * pointer-to-one-row). Walked out here instead: t->next's OWN
	 * dimensions (not t's - t's own outer dimension already got
	 * decayed away by moving to t->next in the first place) become
	 * the bracket group, and only the true, final scalar element
	 * type ever reaches ctypename() directly.
	 */
	if(stars == 1 && p->type == TARRAY) {
		elem = p->next;
		if(isfnptr(elem))	/* an array of function pointers */
			return ctypeptr(elem);
		if(elem->type != TARRAY)
			return smprint("%s*", ctypename(elem));
		dims = "";
		for(; elem->type == TARRAY; elem = elem->next) {
			dn = elem->next->size ? elem->size / elem->next->size : 0;
			dims = smprint("%s[%d]", dims, dn);
		}
		return smprint("%s(*)%s", ctypename(elem), dims);
	}
	return smprint("%s*", ctypename(t));
}

/*
 * C spelling for "pointer to t", for a DECLARATOR (a variable,
 * parameter, or return type) rather than a dereference-cast target -
 * see ctypeptr()'s own header for that other, real-C-type-needing
 * case, and opaquetype()'s for why an aggr/adt/union pointee can
 * safely skip blobtype() entirely here. Structurally identical to
 * ctypeptr() otherwise (same TFUNC handling, verbatim), and used
 * where ctypeptr() used to be for exactly this one call site -
 * ctypename()'s own TIND case, the thing every declarator (cvardecl(),
 * cemit_global()'s function-prototype branch, ...) ultimately reads
 * a pointer's type name through.
 */
static char*
cdeclptr(Type *t)
{
	int stars;
	Type *p, *elem;
	char buf[16], *b, *dims;
	int dn;

	stars = 1;
	for(p = t; p->type == TIND; p = p->next)
		stars++;
	if(p->type == TFUNC) {
		b = buf;
		while(stars-- > 0)
			*b++ = '*';
		*b = '\0';
		return smprint("%s(%s)(%s)", ctypename(p->next), buf, cfnparams(p));
	}
	if(p->type == TAGGREGATE || p->type == TUNION || p->type == TADT || p->type == TXXX) {
		Sym *tag;

		/* origtag first - see blobtype()'s own note on why. */
		tag = p->origtag ? p->origtag : (p->tag ? p->tag : p->sym);
		if(tag) {
			b = buf;
			while(stars-- > 0)
				*b++ = '*';
			*b = '\0';
			return smprint("%s%s", opaquetype(tag), buf);
		}
	}
	/* Pointer to an array - see ctypeptr()'s own, identical case for
	 * the full story (a multi-dimensional array decayed by tyaddr(),
	 * type2.c, reaches this exact function too, via ctypename()'s
	 * own TIND case: `int (*)[2]`-shaped pointer arithmetic on a 2D
	 * array member, not just a value cast). */
	if(stars == 1 && p->type == TARRAY) {
		elem = p->next;
		if(isfnptr(elem))
			return cdeclptr(elem);
		if(elem->type != TARRAY)
			return smprint("%s*", ctypename(elem));
		dims = "";
		for(; elem->type == TARRAY; elem = elem->next) {
			dn = elem->next->size ? elem->size / elem->next->size : 0;
			dims = smprint("%s[%d]", dims, dn);
		}
		return smprint("%s(*)%s", ctypename(elem), dims);
	}
	return smprint("%s*", ctypename(t));
}

static char*
ctypename(Type *t)
{
	if(t == nil)
		return "void";

	switch(t->type) {
	case TVOID:
		return "void";
	case TLINT:
		return "long long";
	case TLUINT:
		return "unsigned long long";
	case TCLONG:
		return "long";
	case TCULONG:
		return "unsigned long";
	case TINT:
		return "int";
	case TUINT:
		return "unsigned int";
	case TSINT:
		return "short";
	case TSUINT:
		return "unsigned short";
	case TCHAR:
		return "unsigned char";
	case TFLOAT:
		return "double";
	case TSFLOAT:
		return "float";
	case TLFLOAT:
		return "long double";
	case TCHANNEL:
		needrt = 1;
		return "AlefChan*";
	case TIND:
		return cdeclptr(t->next);
	case TARRAY:
		/* Not a real declaration (see cvardecl()): reached only
		 * from a cast/dereference target, where the closest C
		 * analogue is a pointer to the element type - needs a
		 * real, dereferenceable type, so ctypeptr() (not
		 * cdeclptr()) here. */
		return ctypeptr(t->next);
	case TFUNC:
		return smprint("%s(*)(%s)", ctypename(t->next), cfnparams(t));
	case TAGGREGATE:
		/*
		 * va_list (include/cshim/stdarg.h declares it as `aggr
		 * va_list { byte b[24]; };` - a real, sized Alef type so it
		 * type-checks normally as a parameter/variable/field type -
		 * see that file's own header) is the one aggr this port
		 * deliberately does NOT emit as an opaque byte blob like
		 * every other one (see this file's own header on why: blobs
		 * are fine for a type only Alef-generated code ever touches,
		 * but va_list needs to be the REAL C va_list, because
		 * OVASTART/OVAARG/OVAEND/OVACOPY pass it straight to the
		 * real, final gcc/clang's own real <stdarg.h> macros/
		 * builtins, which only understand their own real type, not
		 * a look-alike struct of the same size).
		 */
		if((t->origtag && strcmp(t->origtag->name, "va_list") == 0) ||
		   (t->tag && strcmp(t->tag->name, "va_list") == 0))
			return "va_list";
		if(isi128(t)) {		/* __int128: i128prelude */
			needi128 = 1;
			return "__alef_i128";
		}
		return blobtype(t);
	case TUNION:
	case TADT:
	case TPOLY:
		return blobtype(t);
	default:
		return "int";
	}
}

/* Full C declarator for a variable (locals, parameters): unlike
 * ctypename(), handles TARRAY as a real array declaration (`int
 * name[5]`), needed for locals like samples/02_types.l's `int
 * nums[5];` - see the file header note on why aggr/adt/union members
 * never need this (they're never declared individually at all). */
static void
cvardecl(FILE *f, Type *t, char *name)
{
	int n, stars;
	Type *p, *elem;
	char buf[16], *b, *fnparams;

	if(t->type == TARRAY) {
		/*
		 * Every real dimension, not just the outermost: a plain
		 * `%s %s[%d]` with `ctypename(t->next)` giving the
		 * "element" type only worked for one dimension - for two
		 * or more (real C's `int grid[2][2]`, or any locally-
		 * declared multi-dimensional array), ctypename()'s own
		 * TARRAY case would render the SECOND dimension as an
		 * extra, wrong `*` (decayed to a pointer) instead of a
		 * second `[N]` (confirmed: `int grid[2][2]` declared as
		 * `int* grid[2]` - one dimension short, with a stray
		 * pointer instead). Walked here instead, one `[N]` per
		 * TARRAY level, so only the true, final element type
		 * (never itself a TARRAY) ever reaches ctypename().
		 */
		for(elem = t; elem->type == TARRAY; elem = elem->next)
			;
		fnparams = "";
		if(isfnptr(elem)) {
			/* array of function pointers: `int (*name[3])()` */
			b = buf;
			for(p = elem; p->type == TIND; p = p->next)
				*b++ = '*';
			*b = '\0';
			fnparams = cfnparams(p);
			fprintf(f, "%s (%s%s", ctypename(p->next), buf, name);
		} else
			fprintf(f, "%s %s", ctypename(elem), name);
		for(elem = t; elem->type == TARRAY; elem = elem->next) {
			n = elem->next->size ? elem->size / elem->next->size : 0;
			fprintf(f, "[%d]", n);
		}
		if(isfnptr(elem))
			fprintf(f, ")(%s)", fnparams);
		return;
	}
	/*
	 * Function-pointer declarator (`RetType (*name)()` - real C's
	 * `signal()`/qsort()-callback-parameter shape, "the implementation" -
	 * the current implementation): ctypename()/ctypeptr() already spell the TYPE
	 * correctly on their own (`RetType(*)()`, `RetType(**)()`, ...),
	 * but naively appending " name" after that string - like every
	 * other type below - puts the name outside the parens
	 * (`RetType(*)() name`), invalid C. name goes inside the
	 * innermost parens instead, same star count ctypeptr() already
	 * works out.
	 */
	stars = 0;
	for(p = t; p->type == TIND; p = p->next)
		stars++;
	if(stars > 0 && p->type == TFUNC) {
		b = buf;
		while(stars-- > 0)
			*b++ = '*';
		*b = '\0';
		fprintf(f, "%s (%s%s)(%s)", ctypename(p->next), buf, name, cfnparams(p));
		return;
	}
	/* Pointer to array (a decayed `int m[3][3]` parameter): `int (*m)[3]` */
	if(stars > 0 && p->type == TARRAY) {
		b = buf;
		while(stars-- > 0)
			*b++ = '*';
		*b = '\0';
		for(elem = p; elem->type == TARRAY; elem = elem->next)
			;
		fprintf(f, "%s (%s%s)", ctypename(elem), buf, name);
		for(elem = p; elem->type == TARRAY; elem = elem->next) {
			n = elem->next->size ? elem->size / elem->next->size : 0;
			fprintf(f, "[%d]", n);
		}
		return;
	}
	fprintf(f, "%s %s", ctypename(t), name);
}

static void	cexpr(FILE*, Node*);
static void	cstmnt(FILE*, Node*);
static void	cargs(FILE*, Node*);
static void	clocals(FILE*, Node*);
static void	cglobalinit(FILE*, Node*, Type*);
static int	cstrarray(FILE*, Node*, Type*);
static int	cproccall(FILE*, Node*);

/* Is t a pointer-shaped type for the purposes of the frontend's
 * already-resolved byte-offset arithmetic (see the file header)? */
static int
isptrish(Type *t)
{
	return t->type == TIND || t->type == TARRAY || t->type == TCHANNEL;
}

static void
cbinop(FILE *f, char *op, Node *n)
{
	Node *l, *r;

	l = n->left;
	r = n->right;

	if(n->t->type == TIND && (isptrish(l->t) || isptrish(r->t)) &&
	   (n->type == OADDEQ || n->type == OSUBEQ)) {
		/*
		 * Pointer compound assignment (`p += n`/`p -= n`, already
		 * byte-scaled by type.c's tmathop() into the RHS - see the
		 * plain-add/sub case below for that part) needs a DIFFERENT
		 * shape than plain pointer +/-: `l` must stay a real lvalue
		 * for the assignment to target, so - unlike the rvalue case
		 * below, which only ever needs a value - it cannot be
		 * wrapped in a `(unsigned char*)` cast directly: a cast
		 * expression is not an lvalue, so `(unsigned char*)p += n`
		 * is invalid C (caught building lib/port/rand.l through this
		 * port for the first time - none of samples/ has a `+=`/`-=`
		 * on a non-byte pointer). Desugars to `l = (T*)((unsigned
		 * char*)l + n)` instead: one real assignment, `l` named only
		 * as the true lvalue on the left, all the cast-to-bytes-and-
		 * back on the right of `=`.
		 */
		fputc('(', f);
		cexpr(f, l);
		fprintf(f, " = (%s)((unsigned char*)", ctypename(n->t));
		cexpr(f, l);
		fputc(op[0], f);
		if(isptrish(r->t))
			fputs("(unsigned char*)", f);
		cexpr(f, r);
		fputs("))", f);
		return;
	}

	fputc('(', f);
	if(n->t->type == TIND && (isptrish(l->t) || isptrish(r->t))) {
		/*
		 * Pointer arithmetic: always as raw byte offsets (see the
		 * file header) - cast whichever operand(s) are pointer-
		 * shaped to unsigned char*, leave any plain-integer operand
		 * alone so C's pointer+integer scaling (by sizeof(byte)==1)
		 * gives exactly the offset the AST already computed. Only
		 * valid for a pure rvalue (the result is just a value, not
		 * required to be assignable) - see the OADDEQ/OSUBEQ case
		 * above for why `+=`/`-=` need a different shape.
		 *
		 * The whole thing is then cast back to n->t (the real
		 * pointer type type.c's tmathop() already settled on, e.g.
		 * `unsigned int*`, not `unsigned char*`) - without this, the
		 * expression's C type silently doesn't match its own Alef
		 * type, invisibly as long as the result is immediately
		 * re-cast to `unsigned char*` again by whatever consumes it
		 * (true of every generated aggr/adt/union member access),
		 * but a real "incompatible pointer type" error the moment it
		 * is instead stored into a plain typed pointer variable
		 * (caught building lib/port/rand.l's `rng_feed = rng_vec+
		 * LEN-TAP;` through this port for the first time).
		 */
		fprintf(f, "(%s)(", ctypename(n->t));
		fputs("(unsigned char*)", f);
		cexpr(f, l);
		fputs(op, f);
		if(isptrish(r->t))
			fputs("(unsigned char*)", f);
		cexpr(f, r);
		fputc(')', f);
	} else if(n->type == OSUB && isptrish(l->t) && isptrish(r->t)) {
		/*
		 * pointer - pointer: the AST divides the difference by the
		 * element size itself (`(freep - base)/24`), so it must be the
		 * BYTE difference; C's typed subtraction already divided once.
		 * regcomp.l's optimize() shrank its realloc() to nothing.
		 */
		fputs("((unsigned char*)", f);
		cexpr(f, l);
		fputs("-(unsigned char*)", f);
		cexpr(f, r);
		fputc(')', f);
	} else {
		cexpr(f, l);
		fputs(op, f);
		cexpr(f, r);
	}
	fputc(')', f);
}

static void
cflatargs(FILE *f, Node *n, int *first)
{
	if(n == nil)
		return;
	if(n->type == OLIST) {
		cflatargs(f, n->left, first);
		cflatargs(f, n->right, first);
		return;
	}
	if(!*first)
		fputc(',', f);
	*first = 0;
	cexpr(f, n);
}

static void
cargs(FILE *f, Node *n)
{
	int first;

	first = 1;
	fputc('(', f);
	cflatargs(f, n, &first);
	fputc(')', f);
}

/* (a,b,...) tuple operator, used as a value: build the target blob
 * type inline via a GNU statement-expression, copying each flattened
 * element's value into its member's byte offset - the same layout
 * buildtype() already gave the target aggr/tuple type's ->next
 * member chain. See the file header on why aggr/tuple types are
 * opaque byte blobs.
 *
 * n->left is the OLIST chain of elements (parl.y builds the tuple
 * operator as `an(OILIST, elemlist, nil)` - same OLIST shape
 * misc.c's listcount() flattens, see cilist()/cflatargs()), zipped
 * here against n->t's ->member chain (one Type per element, in the
 * same order, set up by buildtype() for the target aggr/tuple type).
 */
static void
ctuplezip(FILE *f, Node *n, Type **m, int tmp)
{
	char *v;

	if(n == nil || *m == nil)
		return;
	if(n->type == OLIST) {
		ctuplezip(f, n->left, m, tmp);
		ctuplezip(f, n->right, m, tmp);
		return;
	}
	/* the blob is raw bytes: each element is stored by memcpy, which
	 * also tells the C compiler the blob is being written */
	if(acctype(*m)) {
		fprintf(f, "__alef_st%d(((unsigned char*)&__alef_t%d)+%d, ",
			accessid(*m), tmp, (*m)->offset);
		cexpr(f, n);
		fputs("); ", f);
	} else {
		v = ctypeptr(*m);
		fprintf(f, "*(%s)(((unsigned char*)&__alef_t%d)+%d) = ", v, tmp, (*m)->offset);
		cexpr(f, n);
		fputs("; ", f);
	}
	*m = (*m)->member;
}

static void
ctuple(FILE *f, Node *n)
{
	char *tn;
	Type *m;
	int tmp;

	tn = ctypename(n->t);
	tmp = tmpcount++;
	fprintf(f, "({ %s __alef_t%d; ", tn, tmp);
	m = n->t->next;
	/* polybox() leaves its (ptr, sig) pair typed as the TPOLY itself */
	if(m == nil && n->t->type == TPOLY)
		m = polyshape->next;
	ctuplezip(f, n->left, &m, tmp);
	fprintf(f, "__alef_t%d; })", tmp);
}

/* Statement-context OLIST flattener: emit each leaf as its own
 * expression-statement (";"-terminated), same recursion shape as
 * cflatargs()/misc.c's listcount(), just for statements rather than
 * comma-separated call arguments. Used for tuple-destructuring's
 * rewritten OASGN chain (cexpr's OASGN/OILIST case) and reusable
 * anywhere else an OLIST of statements needs flattening. */
static void
cilist(FILE *f, Node *n)
{
	if(n == nil)
		return;
	if(n->type == OLIST) {
		cilist(f, n->left);
		cilist(f, n->right);
		return;
	}
	cexpr(f, n);
	fputs("; ", f);
}

/* Collect an OLIST chain's leaves into a flat array, in order. */
static int
flatten(Node *n, Node **arr, int *n_arr, int max)
{
	if(n == nil)
		return 0;
	if(n->type == OLIST) {
		if(flatten(n->left, arr, n_arr, max))
			return 1;
		return flatten(n->right, arr, n_arr, max);
	}
	if(*n_arr >= max)
		return 1;
	arr[(*n_arr)++] = n;
	return 0;
}

/*
 * Portable `par` (no GCC nested functions): each arm is a file-scope
 * static void(void*) that reaches enclosing autos through a frame of
 * pointers filled at the call site. alefc stays free of compiler
 * extensions; the native route does the same idea with a shared RBP.
 */
enum { Maxparcaps = 32 };
typedef struct Parcaps Parcaps;
static struct Parcaps {
	int	id;
	int	n;
	Sym	*sym[Maxparcaps];
	Type	*type[Maxparcaps];
	int	active;		/* 1 while emitting an arm body into pout */
} parcaps;

static int
parcapindex(Sym *s)
{
	int i;

	if(s == nil || !parcaps.active)
		return -1;
	for(i = 0; i < parcaps.n; i++)
		if(parcaps.sym[i] == s)
			return i;
	return -1;
}

static void
parcapadd(Node *n)
{
	int i;

	if(n == nil || n->type != ONAME || n->sym == nil || n->ti == nil)
		return;
	if(n->ti->class != Automatic && n->ti->class != Parameter)
		return;
	for(i = 0; i < parcaps.n; i++)
		if(parcaps.sym[i] == n->sym)
			return;
	if(parcaps.n >= Maxparcaps)
		fatal("cemit: too many automatics captured by par");
	parcaps.sym[parcaps.n] = n->sym;
	parcaps.type[parcaps.n] = n->t != nil ? n->t : n->ti->t;
	parcaps.n++;
}

static void
parcapcollect(Node *n)
{
	if(n == nil)
		return;
	if(n->type == ONAME)
		parcapadd(n);
	parcapcollect(n->left);
	parcapcollect(n->right);
}

/*
 * `proc f(a,b)`/`task f(a,b)`: type2.c's typroc() (see its own
 * comment: "rewrite a proc call from func(arg1, arg2) into
 * ALEF_proc(&func, framesize, arg1, ...)") rewrites this into a call
 * whose args are (in order) the function's address, its frame size,
 * then the original arguments - a calling convention for a native
 * backend's own register-based ABI, meaningless here (see machdep.h's
 * port note on why frame size doesn't mean anything in this port).
 * alefrt.h's real ALEF_proc/ALEF_task instead just take (a plain
 * function pointer, an opaque argument pointer) - pthread_create()'s
 * own shape - so this synthesizes, once per call site, a small struct
 * capturing the real arguments and a trampoline function unpacking it
 * and calling the target for real, and rewrites the call site to
 * build that struct and hand it to ALEF_proc/ALEF_task instead of
 * typroc()'s literal argument list. Returns 1 (handled) if `n` is
 * such a call, 0 otherwise (the generic OCALL path applies).
 */
static int
cproccall(FILE *f, Node *n)
{
	Node *args[Maxproccallargs];
	int nargs, i, tmp;
	char *rtfn, *fname;

	if(n->left->type != ONAME)
		return 0;
	rtfn = n->left->sym->name;
	if(strcmp(rtfn, "ALEF_proc") != 0 && strcmp(rtfn, "ALEF_task") != 0)
		return 0;

	nargs = 0;
	if(flatten(n->right, args, &nargs, Maxproccallargs) || nargs < 2) {
		fprintf(f, "/* TODO(cemit): proc/task call too complex for this "
			"port's trampoline lowering */ 0");
		return 1;
	}
	/* args[0] = &func (OADDR of an ONAME), args[1] = framesize
	 * (unused - see above), args[2..] = the real arguments. */
	fname = csym(args[0]->left->sym->name);
	tmp = tmpcount++;

	/* Forward declaration only, into tout (before fout in the final
	 * file - see cemit_finish()): the call site being emitted right
	 * now (into f, part of fout) needs it visible; the real
	 * definition (into pout, after fout) needs `fname`'s own
	 * definition visible instead, the opposite ordering constraint. */
	fprintf(tout, "typedef struct { ");
	for(i = 2; i < nargs; i++)
		fprintf(tout, "%s a%d; ", ctypename(args[i]->t), i-2);
	fprintf(tout, "} __alef_args%d;\n", tmp);
	fprintf(tout, "static void __alef_tramp%d(void*);\n", tmp);

	fprintf(pout, "static void __alef_tramp%d(void *__alef_argp) { "
		"__alef_args%d *__alef_a = __alef_argp; %s(",
		tmp, tmp, fname);
	for(i = 2; i < nargs; i++)
		fprintf(pout, "%s__alef_a->a%d", i > 2 ? "," : "", i-2);
	fprintf(pout, "); free(__alef_a); }\n");

	fprintf(f, "%s(__alef_tramp%d, ({ __alef_args%d *__alef_p%d = "
		"malloc(sizeof(__alef_args%d)); ",
		rtfn, tmp, tmp, tmp, tmp);
	for(i = 2; i < nargs; i++) {
		fprintf(f, "__alef_p%d->a%d = ", tmp, i-2);
		cexpr(f, args[i]);
		fputs("; ", f);
	}
	fprintf(f, "__alef_p%d; }))", tmp);
	return 1;
}

static void
cconst(FILE *f, Node *n)
{
	switch(n->t->type) {
	case TFLOAT:
	case TSFLOAT:
	case TLFLOAT: {
		/*
		 * `%g`'s own default 6-significant-digit precision isn't
		 * round-trip safe for a real IEEE double (silently re-parses
		 * back as a DIFFERENT value once `cc` reads this text) -
		 * `%.17g` is (the standard, well-known bound: 17 significant
		 * decimal digits always round-trips a 64-bit double exactly).
		 * More important than precision, though: `%g` prints an
		 * EXACT-INTEGER-valued double (5.0, or notably -0.0) with no
		 * '.'/'e' at all ("5", "-0") - syntactically an INTEGER
		 * constant in C, not a floating one. `cc` then parses "-0" as
		 * integer negation of 0 (no negative-zero concept for
		 * integers) and implicitly converts that to `double` - a
		 * silent, wrong +0.0, losing the sign bit entirely. Found
		 * self-hosting this project's own compiler through itself
		 * (Makefile.alef): tree.c's own foldop() fix for `-0.0`
		 * folding correctly to a real negative zero at the AST level
		 * was still being lost right here, at the text-serialization
		 * boundary, for that exact value. Appending ".0" whenever the
		 * formatted text has no '.'/'e'/'E' (a finite value always
		 * prints as plain digits or exponential form - "nan"/"inf"
		 * are the only other `%g` outputs, both already unambiguous)
		 * keeps it a real C floating-point literal, sign and all,
		 * exactly like every other cast/parenthesization here already
		 * takes care to keep the emitted C's own types explicit.
		 */
		char buf[64];

		snprintf(buf, sizeof buf, "%.17g", n->fval);
		if(strpbrk(buf, ".eEnN") == NULL)
			strcat(buf, ".0");
		fprintf(f, "(%s)", buf);
		break;
	}
	case TIND:
	case TARRAY:
	case TCHANNEL:
		if(n->ival == 0)
			fputs("((void*)0)", f);
		else
			fprintf(f, "((%s)%ld)", ctypename(n->t), n->ival);
		break;
	case TINT:
		fprintf(f, "(%ld)", n->ival);
		break;
	default:
		/*
		 * Keep the constant's own type: a folded `(uint)65535` printed
		 * as a bare 65535 is a C int, and `65535 << 31` then
		 * overflows it (undefined) and the next `>>` drags the sign
		 * bit down - where Alef shifts a 32-bit unsigned value.
		 */
		fprintf(f, "((%s)%ld)", ctypename(n->t), n->ival);
		break;
	}
}

static char*
currreg;	/* substituted for OREGISTER while emitting a tuple destructure */

/* The ONAME a statement-expression OBLOCK yields: its rightmost auto. */
static Node*
stmtexprval(Node *n)
{
	Node *y;

	y = n->right;
	if(y == nil && n->left != nil && n->left->ival == StmtExprInner)
		y = n->left->vlval;
	while(y != nil && y->type == OLIST)
		y = y->right;
	return y;
}

/*
 * Memory access and C's aliasing rules.
 *
 * Alef memory is bytes at offsets: an aggregate is a byte blob, a
 * member is `*(T*)((unsigned char*)&base + off)`, and a variable is
 * read at a type other than its declared one when the front end
 * retypes it in place (a member at offset 0). C forbids reading or
 * writing an object through an lvalue of an unrelated type (C99
 * 6.5p7), and an optimizing compiler relies on that: such code is
 * miscompiled. So every such access goes through memcpy, which may
 * copy any object's bytes: a read is __alef_ldN(address), a write
 * __alef_stN(address, value), one pair of static inline functions
 * per C type (accessid()). A compiler turns a fixed-size memcpy into
 * a plain load or store.
 *
 * Where the access is an lvalue being read and written (`x op= y`,
 * `x++`), crmw() reads it into a temporary, runs the operation on the
 * temporary and writes it back: while it does, cexpr() prints the
 * temporary's name for that node (subst/substname).
 */
static Node	*subst;
static char	*substname;
/* an expression statement, whose value is unused: a statement
 * expression emitted for it does not end on its value */
static Node	*voidctx;
static char	**acctypes;	/* ctypename() of each accessor's type */
static char	**accdecls;	/* the name to declare it with */
static int	nacctypes;

/* The accessor pair for type t, created on first use: its number. */
static int
accessid(Type *t)
{
	char *tn, *decl, *star;
	char **na;
	int i, k;

	tn = ctypename(t);
	for(i = 0; i < nacctypes; i++)
		if(strcmp(acctypes[i], tn) == 0)
			return i;
	na = realloc(acctypes, (nacctypes + 1) * sizeof acctypes[0]);
	if(na == nil)
		fatal("out of memory");
	acctypes = na;
	na = realloc(accdecls, (nacctypes + 1) * sizeof accdecls[0]);
	if(na == nil)
		fatal("out of memory");
	accdecls = na;
	acctypes[nacctypes] = strdup(tn);
	if(acctypes[nacctypes] == nil)
		fatal("out of memory");
	i = nacctypes++;
	decl = tn;
	if(strchr(tn, '(') != nil) {
		/* a function pointer (`int(*)()`): name it with a typedef,
		 * the name going after the declarator's stars */
		star = strstr(tn, "(*");
		k = (int)(star - tn) + 1;
		while(tn[k] == '*')
			k++;
		fprintf(hout, "typedef %.*s__alef_at%d%s;\n", k, tn, i, tn + k);
		decl = smprint("__alef_at%d", i);
	}
	accdecls[i] = decl;
	fprintf(hout, "static inline ALEF_MAYBE_UNUSED %s __alef_ld%d(const void *p) "
		"{ %s v; memcpy(&v, p, sizeof v); return v; }\n", decl, i, decl);
	fprintf(hout, "static inline ALEF_MAYBE_UNUSED %s __alef_st%d(void *p, %s v) "
		"{ memcpy(p, &v, sizeof v); return v; }\n", decl, i, decl);
	return i;
}

/* Can a value of type t pass through an accessor (be returned by value)? */
static int
acctype(Type *t)
{
	char *tn;

	if(t == nil || t->type == TARRAY || t->type == TFUNC || t->type == TVOID ||
	   t->size <= 0)
		return 0;
	tn = ctypename(t);
	/* va_list is an array type, which a function cannot return */
	if(strcmp(tn, "va_list") == 0 || strchr(tn, '[') != nil)
		return 0;
	if(strchr(tn, '(') != nil && strstr(tn, "(*") == nil)
		return 0;
	return 1;
}

/*
 * Is n an access to memory at a type C may not assume the memory has:
 * a member (ODOT), an indirection (OIND), a variable read at another
 * type? Those go through the accessors.
 */
static int
punacc(Node *n)
{
	if(n == nil || n == subst)
		return 0;
	switch(n->type) {
	case ONAME:
		if(n->sym == nil || n->ti == nil || n->ti->t == n->t ||
		   parcapindex(n->sym) >= 0)
			return 0;
		break;
	case ODOT:
	case OIND:
		break;
	default:
		return 0;
	}
	return acctype(n->t);
}

static void caddr(FILE*, Node*);

/* The address of the object n designates, as an expression. */
static void
cobjaddr(FILE *f, Node *n)
{
	if(punacc(n)) {
		caddr(f, n);
		return;
	}
	fputs("((unsigned char*)&(", f);
	cexpr(f, n);
	fputs("))", f);
}

/* The address a punacc() access reads or writes, as unsigned char*. */
static void
caddr(FILE *f, Node *n)
{
	switch(n->type) {
	case ONAME:
		fprintf(f, "((unsigned char*)&%s)", csym(n->sym->name));
		break;
	case ODOT:
		fputs("(", f);
		cobjaddr(f, n->left);
		fprintf(f, "+%ld)", n->right != nil ? n->right->ival : 0L);
		break;
	default:	/* OIND */
		fputs("((unsigned char*)(", f);
		cexpr(f, n->left);
		fputs("))", f);
		break;
	}
}

/* Read the punacc() access n. */
static void
cload(FILE *f, Node *n)
{
	fprintf(f, "__alef_ld%d(", accessid(n->t));
	caddr(f, n);
	fputc(')', f);
}

/*
 * n reads and writes x (`x op= y`, `x++`): when x is a punacc()
 * access, emit n on a temporary copy of x, written back after.
 * Returns 0, emitting nothing, when x is a plain C lvalue.
 *	({ unsigned char *a = &x; T v = ld(a); R r = <n on v>; st(a, v); r; })
 */
static int
crmw(FILE *f, Node *n, Node *x)
{
	Node *savesubst;
	char *savename;
	int tmp, id, novalue;

	if(!punacc(x))
		return 0;
	novalue = n == voidctx;
	voidctx = nil;
	id = accessid(x->t);
	tmp = tmpcount++;
	fprintf(f, "({ unsigned char *__alef_ap%d = ", tmp);
	caddr(f, x);
	fprintf(f, "; %s __alef_av%d = __alef_ld%d(__alef_ap%d); ",
		accdecls[id], tmp, id, tmp);
	if(!novalue)
		fprintf(f, "%s __alef_ar%d = ", accdecls[accessid(n->t)], tmp);
	savesubst = subst;
	savename = substname;
	subst = x;
	substname = smprint("__alef_av%d", tmp);
	cexpr(f, n);
	subst = savesubst;
	substname = savename;
	fprintf(f, "; __alef_st%d(__alef_ap%d, __alef_av%d); ", id, tmp, tmp);
	if(!novalue)
		fprintf(f, "__alef_ar%d; ", tmp);
	fputs("})", f);
	return 1;
}

/*
 * `x op= y`. When x is narrower than int (byte, sint, usint), the front
 * end computes in the promoted type and wraps x in a conversion to it
 * (OADDEQ(OCONV(int, x), y)); that conversion is no C lvalue. Store the
 * result back through a pointer instead, x evaluated once:
 *	({ T *p = &x; *p = (T)((P)*p op y); })
 */
static void
ccompound(FILE *f, char *op, Node *n)
{
	Node *l, *x;
	char *tn;
	int tmp;

	l = n->left;
	if(l != nil && crmw(f, n, l->type == OCONV && l->left != nil && l->t != nil ?
	   l->left : l))
		return;
	if(l == nil || l->type != OCONV || l->left == nil || l->t == nil) {
		/* cbinop(): it also knows pointer operands, whose offsets
		 * the front end has already scaled to bytes */
		cbinop(f, smprint("%s=", op), n);
		return;
	}
	x = l->left;
	tn = ctypename(x->t);
	tmp = tmpcount++;
	fprintf(f, "({ %s *__alef_cp%d = &(", tn, tmp);
	cexpr(f, x);
	fprintf(f, "); *__alef_cp%d = (%s)((%s)*__alef_cp%d %s (", tmp, tn,
		ctypename(l->t), tmp, op);
	cexpr(f, n->right);
	fputs(")); })", f);
}

static void
cexpr(FILE *f, Node *n)
{
	Node *l, *r, *y;

	if(n == nil)
		return;
	if(n == subst) {	/* crmw()'s temporary */
		fputs(substname, f);
		return;
	}

	l = n->left;
	r = n->right;

	switch(n->type) {
	case OCONST:
		cconst(f, n);
		break;

	case ONAME: {
		int ci;

		/*
		 * A member access at byte offset 0 needs no pointer
		 * arithmetic to reach - type.c's tydot()/derivetype()
		 * exploit that by reinterpreting the *same* ONAME in place
		 * (n->t set to the member's type, differing from n->ti->t,
		 * the variable's real declared type) rather than
		 * synthesizing OADD(...,0)+OIND like every other offset
		 * does (confirmed with gdb; samples/04_aggr.l's `a.x` for
		 * Point's offset-0 `x` came out this way). That's a free
		 * reinterpretation for a variable already living in memory
		 * (every native backend's model - see the file header) but
		 * not for a C value living directly in a variable/parameter
		 * of the *outer* aggr/adt blob type (this backend's own
		 * model for those - same file header note): reproduce the
		 * address-cast-dereference every other offset already gets.
		 */
		ci = parcapindex(n->sym);
		if(ci >= 0){
			fprintf(f, "(*((__alef_pf%d*)__alef_fp)->c%d)",
				parcaps.id, ci);
			break;
		}
		if(punacc(n)) {
			cload(f, n);
			break;
		}
		if(n->ti && n->ti->t != n->t) {
			fprintf(f, "(*(%s)&%s)", ctypeptr(n->t), csym(n->sym->name));
			break;
		}
		fputs(csym(n->sym->name), f);
		break;
	}

	case OREGISTER:
		fputs(currreg, f);
		break;

	case OTCHKED:
	case OPAR:
		fputc('(', f);
		cexpr(f, l);
		fputc(')', f);
		break;

	case OILIST:
		ctuple(f, n);
		break;

	case ODOT:
		/*
		 * Non-lvalue member select left by tydot (offset in right):
		 * *(T*)((char*)&base + off) — polyshape ptr/sig accesses.
		 */
		if(punacc(n)) {
			cload(f, n);
			break;
		}
		fprintf(f, "(*(%s)((unsigned char*)&(", ctypename(at(TIND, n->t)));
		cexpr(f, l);
		fprintf(f, ")+%ld))", n->right != nil ? n->right->ival : 0L);
		break;

	case OADDR:
		if(l != nil && l->type == ONAME){
			int ci;

			ci = parcapindex(l->sym);
			if(ci >= 0){
				/* Capture slot is already T*. */
				if(l->t->type == TARRAY)
					fprintf(f, "((%s)((__alef_pf%d*)__alef_fp)->c%d)",
						ctypeptr(l->t), parcaps.id, ci);
				else
					fprintf(f, "((__alef_pf%d*)__alef_fp)->c%d",
						parcaps.id, ci);
				break;
			}
		}
		if(l->type == OILIST && l->t != nil) {
			/* `&(a, b)`: a tuple sent by address (ALEF_sndmem) */
			fprintf(f, "((%s[1]){", ctypename(l->t));
			cexpr(f, l);
			fputs("})", f);
		} else if(l->type == OBLOCK && (y = stmtexprval(l)) != nil &&
		   y->t != nil && y->t->type != TARRAY) {
			/*
			 * `&({...})`: a statement expression is an rvalue (a
			 * typeof-narrowed aggregate's `v.x`); a compound literal
			 * array of the value it yields gives it storage for the
			 * rest of the enclosing block. l->t may already be the
			 * member's type; T[1] because GCC won't take an
			 * aggregate expression as `(T){e}`.
			 */
			fprintf(f, "((%s[1]){", ctypename(y->t));
			cexpr(f, l);
			fputs("})", f);
		} else if(l->t->type == TARRAY && l->type == ONAME) {
			/*
			 * `&arr`: take the address explicitly. The name may be
			 * an aggregate retyped as its offset-0 array member
			 * (`g.m` -> ONAME g typed [4]R), which prints as its
			 * first ELEMENT, not something that decays
			 * (regexec.l's `sempty.m[0].sp`).
			 */
			fprintf(f, "((%s)&(", ctypeptr(l->t));
			cexpr(f, l);
			fputs("))", f);
		} else if(l->t->type == TARRAY)
			cexpr(f, l); /* arrays already decay to a pointer */
		else if(punacc(l)) {
			/* the address, not an access: no memcpy */
			fprintf(f, "((%s)", ctypeptr(l->t));
			caddr(f, l);
			fputc(')', f);
		} else {
			fputs("(&", f);
			cexpr(f, l);
			fputc(')', f);
		}
		break;

	case OIND:
		/*
		 * An array reached through a pointer (`g.m` with m at offset
		 * 0 becomes `*(&g)` typed [N]R) is used as a value here, so
		 * it decays: print the pointer, not `*(R*)p` - the first
		 * element (regexec.l's `sempty.m[0].sp`).
		 */
		if(n->t != nil && n->t->type == TARRAY) {
			fprintf(f, "((%s)(", ctypeptr(n->t));
			cexpr(f, l);
			fputs("))", f);
			break;
		}
		if(punacc(n)) {
			cload(f, n);
			break;
		}
		fprintf(f, "(*(%s)(", ctypeptr(n->t));
		cexpr(f, l);
		fputs("))", f);
		break;

	case ORECV:
		/*
		 * `<-c`: type.c's ORECV handling sets ->left to the
		 * ALEF_rcv<T> runtime symbol and ->right to just the
		 * channel (unlike a send's tysend(), which appends a
		 * typesig() signature constant as a second argument), and,
		 * unlike a send, leaves n->type as ORECV instead
		 * of collapsing the whole thing into a plain OCALL. Same
		 * call shape as a send otherwise: append the receive type's
		 * structural signature so
		 * ALEF_rcv<T>'s C signature - matching its ALEF_snd<T>
		 * counterpart's (AlefChan*, value, sig) one, sig unused
		 * either way - lines up.
		 */
		if(n->t != nil && (n->t->type == TAGGREGATE || n->t->type == TUNION ||
		   n->t->type == TADT)) {
			/* `<-c` of a complex type: the type checker passes
			 * (chan, size); libalef fills a caller-supplied object. */
			fprintf(f, "({ %s __alef_rv; ALEF_rcvmem(", ctypename(n->t));
			cexpr(f, r->left);
			fputs(", &__alef_rv, ", f);
			cexpr(f, r->right);
			fprintf(f, ", %lu); __alef_rv; })", typesig(n->t));
			break;
		}
		/* a pointer/channel arrives as ALEF_rcvlint's `long long` */
		if(n->t != nil && (n->t->type == TIND || n->t->type == TCHANNEL))
			fprintf(f, "((%s)", ctypename(n->t));
		cexpr(f, l);
		fputc('(', f);
		cexpr(f, r);
		fprintf(f, ",%lu)", typesig(n->t));
		if(n->t != nil && (n->t->type == TIND || n->t->type == TCHANNEL))
			fputc(')', f);
		break;

	case OCONV:
		fprintf(f, "((%s)", ctypename(n->t));
		cexpr(f, l);
		fputc(')', f);
		break;

	/*
	 * C's va_start/va_end/va_copy/va_arg - see parl.h's own port
	 * note by OVASTART. Emitted verbatim: the real, final gcc/
	 * clang's own real <stdarg.h> (cemit_finish() includes it
	 * unconditionally) gives these their actual meaning - this port
	 * has no codegen of its own for them, deliberately.
	 */
	case OVASTART:
		fputs("va_start(", f);
		cexpr(f, l);
		fputs(", ", f);
		cexpr(f, r);
		fputc(')', f);
		break;

	case OVAEND:
		fputs("va_end(", f);
		cexpr(f, l);
		fputc(')', f);
		break;

	case OVACOPY:
		fputs("va_copy(", f);
		cexpr(f, l);
		fputs(", ", f);
		cexpr(f, r);
		fputc(')', f);
		break;

	case OVAARG:
		fprintf(f, "va_arg(");
		cexpr(f, l);
		fprintf(f, ", %s)", ctypename(n->t));
		break;

	/*
	 * Real C's comma operator - see type.c's own port note by its
	 * OCOMMA case, and parl.y's by term's `'(' telist ')'`
	 * alternative. C already has this operator with exactly these
	 * semantics, so - like OVASTART and friends above - there is no
	 * codegen of our own to do beyond a verbatim, parenthesized
	 * passthrough.
	 */
	case OCOMMA:
		fputc('(', f);
		cexpr(f, l);
		fputs(", ", f);
		cexpr(f, r);
		fputc(')', f);
		break;

	/*
	 * Real C's ternary conditional - see type.c's own port note by
	 * its OCOND case. Same reasoning as OCOMMA just above: C already
	 * has this operator with exactly these semantics, verbatim
	 * passthrough.
	 */
	case OCOND:
		fputc('(', f);
		cexpr(f, l);
		fputs(" ? ", f);
		cexpr(f, r->left);
		fputs(" : ", f);
		cexpr(f, r->right);
		fputc(')', f);
		break;

	case OCALL:
		/*
		 * Every runtime entry point (proc/task/chan send-recv/
		 * doselect/check - see codegen_c.c's runtime[] table) is,
		 * by construction, an OCALL whose callee is exactly one of
		 * these ALEF_-prefixed (or ALEFcheck) ONAMEs - the one place a plain
		 * name-prefix check reliably catches all of them without
		 * hardcoding each one separately (see cemit_finish()'s own
		 * note on why this matters: needrt gates the alefrt.h
		 * #include so plain-C input never has to see it).
		 */
		if(l->type == ONAME && l->sym != nil &&
		   (strncmp(l->sym->name, "ALEF_", 5) == 0 || strcmp(l->sym->name, "ALEFcheck") == 0))
			needrt = 1;
		/* __atomic_* / __sync_* builtins, lowered by type.c */
		if(l->type == ONAME && l->sym != nil && strncmp(l->sym->name, "__alef_atomic_", 14) == 0)
			needatomic = 1;
		/* An adt method declared in a header and defined elsewhere
		 * (<alef.h>'s Lock.lock is the runtime's Lock_lock): C99 needs
		 * a prototype before the call. */
		if(l->type == ONAME && l->sym != nil)
			cmethodproto(l);
		/* `check` calls through the pointer: `(*ALEFcheck)(loc, msg)` */
		if(l->type == OIND && l->left != nil && l->left->type == ONAME &&
		   l->left->sym != nil && strcmp(l->left->sym->name, "ALEFcheck") == 0)
			needrt = 1;
		if(cproccall(f, n))
			break;
		/* `alloc` reserves zeroed storage (the reference manual):
		 * the front end's allocnode call becomes calloc(1, size) */
		if(l->type == ONAME && allocnode != nil && l->sym == allocnode->sym &&
		   r != nil && r->type != OLIST) {
			fputs("calloc(1, ", f);
			cexpr(f, r);
			fputc(')', f);
			break;
		}
		if(l->type == OIND) {
			fputs("(*", f);
			cexpr(f, l->left);
			fputc(')', f);
		} else
			cexpr(f, l);
		cargs(f, r);
		break;

	case OADD:
		cbinop(f, "+", n);
		break;
	case OSUB:
		cbinop(f, "-", n);
		break;
	case OMUL:
		cbinop(f, "*", n);
		break;
	case ODIV:
		cbinop(f, "/", n);
		break;
	case OMOD:
		cbinop(f, "%", n);
		break;
	case OLAND:
		cbinop(f, "&", n);
		break;
	case OLOR:
		cbinop(f, "|", n);
		break;
	case OXOR:
		cbinop(f, "^", n);
		break;
	case OCAND:
		cbinop(f, "&&", n);
		break;
	case OCOR:
		cbinop(f, "||", n);
		break;
	case OLSH:
	case OALSH:
		cbinop(f, "<<", n);
		break;
	case ORSH:
	case OARSH:
		cbinop(f, ">>", n);
		break;
	case OEQ:
		cbinop(f, "==", n);
		break;
	case ONEQ:
		cbinop(f, "!=", n);
		break;
	case OLT:
		cbinop(f, "<", n);
		break;
	case OGT:
		cbinop(f, ">", n);
		break;
	case OLEQ:
		cbinop(f, "<=", n);
		break;
	case OGEQ:
		cbinop(f, ">=", n);
		break;
	/*
	 * type.c's condchk rewrites OLT/OGT/OGEQ/OLEQ into these when
	 * either operand is unsigned-typed (see its own comment: "if
	 * MUNSIGNED ... n->type = OLO/OHI/OHIS/OLOS"), purely so each
	 * native backend could pick a machine unsigned-compare
	 * instruction instead of a signed one - a distinction that only
	 * matters at the instruction-selection level those backends
	 * owned. C's own </>/<=/>= already compare unsigned when both
	 * sides are (and every unsigned Alef type is emitted as a real
	 * unsigned C type - see ctypename()), so plain reuse of the
	 * signed case's operator string is correct, not an approximation.
	 * Before this, these four fell through to the default case's
	 * `TODO(cemit): unhandled expr` stub - emitting a bare 0 in place
	 * of the actual comparison, always false: none of samples/ ever
	 * compares two unsigned values with </>/<=/>=. Found compiling
	 * libalef/std/rand.l for the first time - a wraparound check
	 * (`rng_tap < rng_vec`) silently always-false let a pointer walk
	 * off the end of its buffer, segfaulting in lrand().
	 */
	case OLO:
		cbinop(f, "<", n);
		break;
	case OHI:
		cbinop(f, ">", n);
		break;
	case OLOS:
		cbinop(f, "<=", n);
		break;
	case OHIS:
		cbinop(f, ">=", n);
		break;

	case OASGN:
		if(l->type == OILIST) {
			/*
			 * Tuple destructuring `(a,b) = rhs;`: type3.c's
			 * tupleasgn() already rewrote `l` into a chain of
			 * OASGN(dest, *(T*)(OREGISTER+off)) nodes - one per
			 * destination - assuming a register holds rhs's
			 * address (a real register on the native backends
			 * this was written for; dropped here, see parl.h's
			 * port note). Materialize rhs into a temporary and
			 * point a synthesized pointer variable at it instead,
			 * substituted for every OREGISTER while emitting l's
			 * chain.
			 */
			char *tn, *savereg;
			int tmp, novalue;

			novalue = n == voidctx;
			voidctx = nil;
			tn = ctypename(n->t);
			tmp = tmpcount++;
			fprintf(f, "({ %s __alef_v%d = (", tn, tmp);
			cexpr(f, r);
			fprintf(f, "); unsigned char *__alef_reg%d = (unsigned char*)&__alef_v%d; ",
				tmp, tmp);
			savereg = currreg;
			currreg = smprint("__alef_reg%d", tmp);
			/*
			 * l is the OILIST the parser built for `(a,b)`;
			 * type3.c's tupleasgn()/mkasgn() rewrote its ->left
			 * (an OLIST chain, same shape misc.c's listcount()
			 * flattens) into one OASGN(dest, ...) leaf per
			 * destination, in place. l->right is unused here.
			 */
			cilist(f, l->left);
			currreg = savereg;
			if(novalue)
				fputs("})", f);
			else
				fprintf(f, "__alef_v%d; })", tmp);
			break;
		}
		if(punacc(l)) {
			fprintf(f, "__alef_st%d(", accessid(l->t));
			caddr(f, l);
			fputs(", ", f);
			cexpr(f, r);
			fputc(')', f);
			break;
		}
		fputc('(', f);
		cexpr(f, l);
		fputs("=", f);
		cexpr(f, r);
		fputc(')', f);
		break;

	case OADDEQ:
		ccompound(f, "+", n);
		break;
	case OSUBEQ:
		ccompound(f, "-", n);
		break;
	case OMULEQ:
		ccompound(f, "*", n);
		break;
	case ODIVEQ:
		ccompound(f, "/", n);
		break;
	case OMODEQ:
		ccompound(f, "%", n);
		break;
	case ORSHEQ:
		ccompound(f, ">>", n);
		break;
	case OLSHEQ:
		ccompound(f, "<<", n);
		break;
	case OANDEQ:
		ccompound(f, "&", n);
		break;
	case OOREQ:
		ccompound(f, "|", n);
		break;
	case OXOREQ:
		ccompound(f, "^", n);
		break;

	case ONOT:
		fputs("(!", f);
		cexpr(f, l);
		fputc(')', f);
		break;

	case OPINC:
		completepointee(l->t);
		if(crmw(f, n, l))
			break;
		fputc('(', f);
		cexpr(f, l);
		fputs(")++", f);
		break;
	case OPDEC:
		completepointee(l->t);
		if(crmw(f, n, l))
			break;
		fputc('(', f);
		cexpr(f, l);
		fputs(")--", f);
		break;
	case OEINC:
		completepointee(l->t);
		if(crmw(f, n, l))
			break;
		fputs("(++", f);
		cexpr(f, l);
		fputc(')', f);
		break;
	case OEDEC:
		completepointee(l->t);
		if(crmw(f, n, l))
			break;
		fputs("(--", f);
		cexpr(f, l);
		fputc(')', f);
		break;

	case OBLOCK:
		/*
		 * polyxerox/typepoly/polybox statement-expression: declare
		 * autos on the right (ONAME or OLIST of them), run left,
		 * yield the rightmost ONAME (GNU ({…})).
		 */
		if(r == nil && l != nil && l->ival == StmtExprInner)
			r = l->vlval;		/* `({ })`: see type.c */
		fputs("({\n", f);
		if(r != nil)
			clocals(f, r);
		cstmnt(f, l);
		if((y = stmtexprval(n)) != nil){
			cexpr(f, y);
			fputs(";\n", f);
		}
		fputs("})", f);
		break;

	default:
		fprintf(f, "/* TODO(cemit): unhandled expr %s */ 0", treeop[(uchar)n->type]);
		break;
	}
}

/*
 * `alt`: build an AlefAltCase per OCASE, dispatch through
 * ALEF_doselect() (alt.c), then run the winning case's body. See the
 * runtime's alefrt.h for the contract.
 *
 * Each OCASE's condition expression is, by this point, one of three
 * shapes typechk()'s OSELECT/tysend()/ORECV handling already reduces
 * every channel operation to (confirmed via `alefc -d t`, see the
 * file header):
 *   case <-c:          ORECV(fn, chan)                    - discard
 *   case x = <-c:       OASGN(x, ORECV(fn, chan))           - store
 *   case c <-= v:       OCALL(ALEF_snd<T>, (chan, v, sig))  - send
 * (the same OASGN(OSEND,...)->OCALL collapse a plain `c<-=v;`
 * statement goes through - see tysend()'s port note in type2.c).
 */
static int compbegin(int);
static void compend(void);
static void complabels(FILE *, int, int);

static void
/*
 * `chn`, not `chan` (this function's own original parameter/local
 * name) - `chan` is one of Alef's own reserved keyword tokens (see
 * lex.c's keyword table) - a real, confirmed collision self-hosting
 * this project's own compiler through itself (Makefile.alef): a plain
 * C identifier this file's own author picked long before any of this
 * self-hosting work, now rejected outright at parse time when THIS
 * file itself is compiled by alefc instead of the system `cc`. Purely
 * a local rename (never part of any external API/ABI this file
 * exposes) - `uint` in include/compat/u.h hit the same collision
 * earlier this session, but needed an `ALEFC_SELFHOST`-guarded
 * `#ifdef` instead since that one has to keep working for the
 * ordinary, non-self-hosted `cc` build too; this one doesn't.
 */
caseinfo(Node *cond, Node **chn, int *issend, Node **dst, Node **val, int *size, ulong *sig)
{
	Node *e;

	e = cond;
	*dst = nil;
	*val = nil;
	if(e->type == OASGN) {
		*dst = e->left;
		e = e->right;
	}
	if(e->type == ORECV) {
		*issend = 0;
		/* a complex element type: the checker passes OLIST(chan, size) */
		*chn = e->right->type == OLIST ? e->right->left : e->right;
		/* e->t: the variant a `case v = <-c:` picked (tvariant()),
		 * which is just the element type on an ordinary channel */
		*size = e->t->size;
		*sig = typesig(e->t);
		return;
	}
	/* Send: OCALL(fn, OLIST(chan, OLIST(value, sig))) */
	*issend = 1;
	*chn = e->right->left;
	*val = e->right->right->left;
	*size = (*val)->t->size;
	*sig = typesig((*val)->t);
}

static void
cselectsetup(FILE *f, Node *cases, int *idx)
{
	Node *chn, *dst, *val;
	int issend, size;
	ulong sig;

	if(cases == nil)
		return;
	if(cases->type == OLIST) {
		cselectsetup(f, cases->left, idx);
		cselectsetup(f, cases->right, idx);
		return;
	}
	if(cases->type != OCASE) {
		fprintf(f, "/* TODO(cemit): alt: only plain channel-op cases are supported, "
			"skipping a %s */\n", treeop[(uchar)cases->type]);
		return;
	}
	caseinfo(cases->left, &chn, &issend, &dst, &val, &size, &sig);
	if(issend) {
		fprintf(f, "%s __alef_sv%d = ", ctypename(val->t), *idx);
		cexpr(f, val);
		fputs(";\n", f);
	}
	/* `case (a, b) = <-c:` receives into a buffer; cselectbody() unpacks it */
	if(!issend && dst != nil && dst->type == OILIST)
		fprintf(f, "%s __alef_rt%d;\n", ctypename(chn->t->next), *idx);
	fprintf(f, "__alef_cases[%d] = (AlefAltCase){", *idx);
	cexpr(f, chn);
	fprintf(f, ", %d, ", issend);
	if(issend)
		fprintf(f, "&__alef_sv%d, 0", *idx);
	else {
		fputs("0, ", f);
		if(dst != nil && dst->type == OILIST)
			fprintf(f, "&__alef_rt%d", *idx);
		else if(dst) {
			fputc('&', f);
			cexpr(f, dst);
		} else
			fputs("0", f);
	}
	fprintf(f, ", %d, %lu};\n", size, sig);
	(*idx)++;
}

/*
 * A tuple-destructuring receive case: tupleasgn() rewrote the OILIST's
 * ->left into OASGN(dest, *(T*)(OREGISTER+off)) leaves, as for a plain
 * `(a, b) = <-c;` (cexpr()'s OASGN) - here OREGISTER is the buffer
 * cselectsetup() gave the case.
 */
static void
cselectunpack(FILE *f, Node *cond, int i)
{
	char *savereg;

	if(cond == nil || cond->type != OASGN || cond->left == nil ||
	   cond->left->type != OILIST)
		return;
	fprintf(f, "{ unsigned char *__alef_rr%d = (unsigned char*)&__alef_rt%d; ", i, i);
	savereg = currreg;
	currreg = smprint("__alef_rr%d", i);
	cilist(f, cond->left->left);
	currreg = savereg;
	fputs("}\n", f);
}

static void
cselectbody(FILE *f, Node *cases, int *idx)
{
	Node *casearr[64], *condarr[64];
	int ncase, i, hasbrk;
	Node *b, *stack[64];
	int sp;

	ncase = 0;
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
			continue;
		if(ncase >= 64)
			break;
		casearr[ncase] = c;
		condarr[ncase] = c->left;
		ncase++;
	}
	for(i = 0; i < ncase; i++){
		fprintf(f, "case %d:\n", i);
		hasbrk = 0;
		b = casearr[i]->right;
		while(b != nil && b->type == OLIST && b->right != nil)
			b = b->right;
		if(b != nil && b->type == OLIST)
			b = b->left;
		if(b != nil && b->type == OBREAK)
			hasbrk = 1;
		cselectunpack(f, condarr[i], i);
		cstmnt(f, casearr[i]->right);
		if(hasbrk)
			;
		else if(i + 1 < ncase){
			/* Force next case's communication, then fall through. */
			fputs("{\n", f);
			cexpr(f, condarr[i + 1]);
			fputs(";\n}\n", f);
		}else
			fputs("break;\n", f);
	}
	*idx = ncase;
}

static int
ncases(Node *cases)
{
	if(cases == nil)
		return 0;
	if(cases->type == OLIST)
		return ncases(cases->left) + ncases(cases->right);
	return cases->type == OCASE;
}

static void
cselect(FILE *f, Node *n)
{
	int n1, idx, id;

	needrt = 1;	/* AlefAltCase/ALEF_doselect below - see cemit_finish() */
	n1 = ncases(n->left);
	fprintf(f, "{ AlefAltCase __alef_cases[%d]; int __alef_sel;\n", n1 > 0 ? n1 : 1);
	idx = 0;
	cselectsetup(f, n->left, &idx);
	fprintf(f, "__alef_sel = ALEF_doselect(__alef_cases, %d);\n", n1);
	id = compbegin(0);
	fputs("switch(__alef_sel) {\n", f);
	idx = 0;
	cselectbody(f, n->left, &idx);
	fputs("}\n", f);
	complabels(f, id, 0);
	fputs("}\n", f);
	compend();
}

/*
 * `break N` / `continue N` (N > 1) leave or resume the N-th enclosing
 * compound (loop, switch, alt), which C cannot spell: every compound
 * gets an id and, when needed, a label after it (break) or at the end of
 * its body (continue).
 */
enum { Maxcomp = 64 };
static struct { int id; int isloop; } comp[Maxcomp];
static int ncomp, compids;
/* which break/continue labels a goto actually targets (unused labels warn) */
enum { Maxcompids = 1<<16 };
static unsigned char brkused[Maxcompids], contused[Maxcompids];

static void
complabels(FILE *f, int id, int cont)
{
	if(cont && id < Maxcompids && contused[id])
		fprintf(f, "__alef_cont%d:;\n", id);
	if(!cont && id < Maxcompids && brkused[id])
		fprintf(f, "__alef_brk%d:;\n", id);
}

static int
compbegin(int isloop)
{
	if(ncomp >= Maxcomp)
		return 0;
	comp[ncomp].id = compids++;
	comp[ncomp].isloop = isloop;
	return comp[ncomp++].id;
}

static void
compend(void)
{
	if(ncomp > 0)
		ncomp--;
}

/* A label's C name: the front end's own (tree.c's mklab(), `.labN` -
 * a spelling no user label can have) is no C identifier. */
static char*
clabel(char *name)
{
	if(name[0] == '.')
		return smprint("__alef_%s", name+1);
	return name;
}

/*
 * A condition (if, while, for, do-while). cexpr() parenthesizes every
 * binary expression, so `a == b` as a condition would read
 * `if((a==b))`, which compilers flag as a possible mistyped `=`. For
 * an equality test the outer pair is dropped; any other expression
 * (an assignment above all) keeps it.
 */
static void
ccond(FILE *f, Node *n)
{
	char *buf;
	size_t len, i;
	int depth;
	FILE *m;

	if(n == nil || (n->type != OEQ && n->type != ONEQ)) {
		cexpr(f, n);
		return;
	}
	buf = nil;
	len = 0;
	m = open_memstream(&buf, &len);
	if(m == nil) {
		cexpr(f, n);
		return;
	}
	cexpr(m, n);
	fclose(m);
	/* drop the first '(' only if it is closed by the last ')' */
	depth = 0;
	for(i = 0; i < len; i++) {
		if(buf[i] == '(')
			depth++;
		else if(buf[i] == ')' && --depth == 0)
			break;
	}
	if(len >= 2 && buf[0] == '(' && i == len - 1)
		fwrite(buf + 1, 1, len - 2, f);
	else
		fwrite(buf, 1, len, f);
	free(buf);
}

static void
cstmnt(FILE *f, Node *n)
{
	Node *l, *r, *clauses, *rest;
	char *lab;
	int id;

	if(n == nil)
		return;

	l = n->left;
	r = n->right;

	switch(n->type) {
	case OLIST: {
		/*
		 * Statement lists are left-deep: one C call per OLIST node
		 * overflowed the compiler's own stack on a long function
		 * (thousands of statements). Walk the list with a growing
		 * work stack instead, as the native backend's gen_stmt does.
		 */
		Node **work, **grown, *cur;
		size_t used, cap;

		cap = 64;
		used = 0;
		work = malloc(cap * sizeof(*work));
		if(work == nil)
			fatal("out of memory walking a statement list");
		work[used++] = n;
		while(used != 0) {
			cur = work[--used];
			if(cur == nil)
				continue;
			if(cur->type != OLIST) {
				cstmnt(f, cur);
				continue;
			}
			if(used + 2 > cap) {
				cap *= 2;
				grown = realloc(work, cap * sizeof(*work));
				if(grown == nil) {
					free(work);
					fatal("out of memory walking a statement list");
				}
				work = grown;
			}
			work[used++] = cur->right;
			work[used++] = cur->left;
		}
		free(work);
		break;
	}

	case OBLOCK:
		fputs("{\n", f);
		clocals(f, r);
		cstmnt(f, l);
		fputs("}\n", f);
		break;

	case OLBLOCK:
		/*
		 * Guarded block `!{ … }`: mutual exclusion via ALEF_guard*.
		 */
		{
			static int nguard;

			/* one static AlefGuard per site, private to this unit */
			needrt = 1;
			fprintf(tout, "static AlefGuard __alef_guard%d;\n", nguard);
			fprintf(f, "{ ALEF_guardenter(&__alef_guard%d);\n", nguard);
			clocals(f, r);
			cstmnt(f, l);
			fprintf(f, "ALEF_guardleave(&__alef_guard%d); }\n", nguard);
			nguard++;
		}
		break;

	case OTCHKED:
		cstmnt(f, l);
		break;

	case OIF:
		fputs("if(", f);
		ccond(f, l);
		fputs(") {\n", f);
		if(r && r->type == OELSE) {
			cstmnt(f, r->left);
			fputs("} else {\n", f);
			cstmnt(f, r->right);
			fputs("}\n", f);
		} else {
			if(r)
				cstmnt(f, r);
			fputs("}\n", f);
		}
		break;

	case OFOR:
		/* left = OLIST(init, OLIST(cond, incr)), right = body */
		id = compbegin(1);
		clauses = l;
		rest = (clauses && clauses->type == OLIST) ? clauses->right : nil;
		fputs("for(", f);
		if(clauses)
			cexpr(f, clauses->type == OLIST ? clauses->left : clauses);
		fputs("; ", f);
		if(rest)
			ccond(f, rest->left);
		fputs("; ", f);
		if(rest)
			cexpr(f, rest->right);
		fputs(") {\n", f);
		cstmnt(f, r);
		complabels(f, id, 1);
		fputs("}\n", f);
		complabels(f, id, 0);
		compend();
		break;

	case OWHILE:
		id = compbegin(1);
		fputs("while(", f);
		ccond(f, l);
		fputs(") {\n", f);
		cstmnt(f, r);
		complabels(f, id, 1);
		fputs("}\n", f);
		complabels(f, id, 0);
		compend();
		break;

	case ODWHILE:
		id = compbegin(1);
		fputs("do {\n", f);
		cstmnt(f, r);
		complabels(f, id, 1);
		fputs("} while(", f);
		ccond(f, l);
		fputs(");\n", f);
		complabels(f, id, 0);
		compend();
		break;

	case OSWITCH:
		id = compbegin(0);
		fputs("switch(", f);
		cexpr(f, l);
		fputs(") {\n", f);
		cstmnt(f, r);
		fputs("}\n", f);
		complabels(f, id, 0);
		compend();
		break;

	case OCASE:
		fputs("case ", f);
		if(l && l->type == OCONST)
			cexpr(f, l);
		else
			fputs("/* TODO(cemit): non-constant case */ 0", f);
		fputs(":\n", f);
		cstmnt(f, r);
		break;

	case ODEFAULT:
		fputs("default:\n", f);
		cstmnt(f, r);
		break;

	case OGOTO:
		fprintf(f, "goto %s;\n", clabel(n->sym->name));
		break;

	case OLABEL:
		fprintf(f, "%s:;\n", clabel(n->sym->name));
		cstmnt(f, l);
		break;

	case OBECOME:
		/* become f(args): the frame must be reused, even at -O0 */
		if(l != nil && l->type == OCALL)
			fputs("ALEF_MUSTTAIL ", f);
		/* fall through */
	case ORET:
		fputs("return", f);
		if(l) {
			fputc(' ', f);
			cexpr(f, l);
		}
		fputs(";\n", f);
		break;

	case OBREAK:
		if(n->ival > 1 && (int)n->ival <= ncomp) {
			if(comp[ncomp - n->ival].id < Maxcompids)
				brkused[comp[ncomp - n->ival].id] = 1;
			fprintf(f, "goto __alef_brk%d;\n", comp[ncomp - n->ival].id);
		}
		else
			fputs("break;\n", f);
		break;
	case OCONT:
		if(n->ival > 1 && (int)n->ival <= ncomp && comp[ncomp - n->ival].isloop) {
			if(comp[ncomp - n->ival].id < Maxcompids)
				contused[comp[ncomp - n->ival].id] = 1;
			fprintf(f, "goto __alef_cont%d;\n", comp[ncomp - n->ival].id);
		}
		else
			fputs("continue;\n", f);
		break;

	case ORESCUE:
		lab = nil;
		if(l && l->type == OLABEL) {
			lab = l->sym->name;
			l = l->left;
		} else
			lab = smprint("__alef_rescue%d", labcount++);
		fprintf(f, "goto __alef_skip%d;\n%s:;\n", labcount, lab);
		cstmnt(f, l);
		fprintf(f, "__alef_skip%d:;\n", labcount);
		labcount++;
		currescue = lab;
		break;

	case ORAISE:
		fprintf(f, "goto %s;\n", n->left != nil ? n->left->sym->name : currescue);
		break;

	case OSELECT:
		cselect(f, n);
		break;

	case OPAR: {
		/*
		 * True parallel `par { s1; s2; … }` via ALEF_par. Arms are
		 * file-scope static functions (portable C99 — no GCC nested
		 * functions). Enclosing automatics are reached through a
		 * pointer frame filled at the call site.
		 */
		Node *blk, *stmts[32], *bloclocals;
		int i, ns, pid, ci;
		Parcaps outer;
		static int npar;

		/*
		 * A par nested in another's arm gets its own pid up front (the
		 * counter used to advance only at the end, so both shared one)
		 * and runs with the outer's capture state saved: its arms are
		 * emitted in between, and the outer's must be intact after.
		 */
		outer = parcaps;
		pid = npar++;
		needrt = 1;
		blk = l;
		bloclocals = nil;
		if(blk != nil && (blk->type == OBLOCK || blk->type == OLBLOCK)){
			bloclocals = blk->right;
			blk = blk->left;
		}
		ns = 0;
		if(blk != nil)
			flatten(blk, stmts, &ns, 32);

		parcaps.id = pid;
		parcaps.n = 0;
		parcaps.active = 0;
		for(i = 0; i < ns; i++)
			parcapcollect(stmts[i]);

		if(parcaps.n > 0){
			fprintf(tout, "typedef struct { ");
			for(i = 0; i < parcaps.n; i++) {
				cvardecl(tout, at(TIND, parcaps.type[i]),
					smprint("c%d", i));
				fputs("; ", tout);
			}
			fprintf(tout, "} __alef_pf%d;\n", pid);
		}
		for(i = 0; i < ns; i++)
			fprintf(tout, "static void __alef_par%d_%d(void*);\n",
				pid, i);

		/* Each arm is built aside and appended whole: a par nested in
		 * it appends its own arms to pout meanwhile, and those must not
		 * land inside this function's body. */
		parcaps.active = 1;
		for(i = 0; i < ns; i++){
			char *abuf;
			size_t alen;
			FILE *af;

			af = open_memstream(&abuf, &alen);
			cstmnt(af, stmts[i]);
			fclose(af);
			fprintf(pout,
				"static void __alef_par%d_%d(void *__alef_fp){\n"
				"(void)__alef_fp;\n",
				pid, i);
			fputs(abuf, pout);
			fputs("}\n", pout);
			free(abuf);
		}
		parcaps.active = 0;

		fputs("{\n", f);
		if(bloclocals != nil)
			clocals(f, bloclocals);
		if(parcaps.n > 0){
			fprintf(f, "__alef_pf%d __alef_frm%d = {", pid, pid);
			for(i = 0; i < parcaps.n; i++){
				fputs(i ? ", " : "", f);
				/* inside an outer arm, a variable it captured is
				 * already a pointer in the outer's frame */
				ci = -1;
				if(outer.active)
					for(ci = outer.n-1; ci >= 0; ci--)
						if(outer.sym[ci] == parcaps.sym[i])
							break;
				if(ci >= 0)
					fprintf(f, "((__alef_pf%d*)__alef_fp)->c%d", outer.id, ci);
				else
					fprintf(f, "&%s", csym(parcaps.sym[i]->name));
			}
			fputs("};\n", f);
		}
		fprintf(f, "void (*__alef_pfns%d[])(void*) = {", pid);
		for(i = 0; i < ns; i++)
			fprintf(f, "%s__alef_par%d_%d", i ? ", " : "", pid, i);
		fprintf(f, "};\nALEF_par(__alef_pfns%d, %d, ", pid, ns);
		if(parcaps.n > 0)
			fprintf(f, "(void*)&__alef_frm%d);\n}\n", pid);
		else
			fputs("(void*)0);\n}\n", f);
		parcaps = outer;
		break;
	}

	case OSETDECL:
		break;

	default:
		voidctx = n;
		cexpr(f, n);
		voidctx = nil;
		fputs(";\n", f);
		break;
	}
}

/* Local variable declarations for one block - see parl.y's port note
 * on why OBLOCK/OLBLOCK now carry this (->right) at all. n is the
 * OLIST chain of ONAME leaves autodecl()/applytype() already tagged
 * with each local's Type. */
static void
clocals(FILE *f, Node *n)
{
	if(n == nil)
		return;
	if(n->type == OLIST) {
		clocals(f, n->left);
		clocals(f, n->right);
		return;
	}
	if(n->type != ONAME)
		return;
	/* a block-scope `static` keeps its storage and its initializer */
	if((n->ti != nil ? n->ti->class : n->t->class) == Internal) {
		fputs(n->t->tls ? "static __thread " : "static ", f);
		if(n->t->alignreq > 0)
			fprintf(f, "__attribute__((aligned(%d))) ", n->t->alignreq);
		cvardecl(f, n->t, csym(n->sym->name));
		n->init = i128fixinit(n->init, n->t);
		if(n->init) {
			fputs(" = ", f);
			if(!cstrarray(f, n->init, n->t))
				cglobalinit(f, n->init, n->t);
		}
		fputs(";\n", f);
		return;
	}
	cvardecl(f, n->t, csym(n->sym->name));
	fputs(";\n", f);
}

static void
cparams(FILE *f, Node *n, int *first)
{
	if(n == nil)
		return;
	if(n->type == OLIST) {
		cparams(f, n->left, first);
		cparams(f, n->right, first);
		return;
	}
	if(n->type == OVARARG) {
		if(!*first)
			fputc(',', f);
		*first = 0;
		fputs("...", f);
		return;
	}
	if(n->t->type == TVOID)
		return; /* Alef's `(void)` formal parameter list: no args */
	if(!*first)
		fputc(',', f);
	*first = 0;
	if(n->type == OPROTO || n->sym == nil) {	/* also an adt method's `*Adt` receiver */
		/* Unnamed parameter (`tname` alone in an arglist, e.g.
		 * `print`'s `byte*` - parl.y's tuplearg rule): C allows
		 * this in a bare prototype but not a function definition,
		 * so give it a name either way. */
		fputs("ALEF_MAYBE_UNUSED ", f);	/* no -Wunused-parameter */
		cvardecl(f, n->t, smprint("__unused%d", tmpcount++));
		return;
	}
	cvardecl(f, n->t, csym(n->sym->name));
}

/* cparams() without the names: a function type's parameter types */
static void
cabsparams(FILE *f, Node *n, int *first)
{
	if(n == nil)
		return;
	if(n->type == OLIST) {
		cabsparams(f, n->left, first);
		cabsparams(f, n->right, first);
		return;
	}
	if(n->type != OVARARG && (n->t == nil || n->t->type == TVOID))
		return;
	if(!*first)
		fputc(',', f);
	*first = 0;
	if(n->type == OVARARG)
		fputs("...", f);
	else
		fputs(ctypename(n->t), f);
}

/*
 * The parameter list of function type fn, for a function pointer's
 * type: `int, char*`, `void` for none. A function type with no
 * parameter information keeps the empty list.
 */
static char*
cfnparams(Type *fn)
{
	char *buf;
	size_t len;
	FILE *pf;
	int first;

	if(fn == nil || fn->proto == nil)
		return "";
	buf = nil;
	len = 0;
	pf = open_memstream(&buf, &len);
	if(pf == nil)
		return "";
	first = 1;
	cabsparams(pf, fn->proto->left, &first);
	if(first)
		fputs("void", pf);
	fclose(pf);
	return buf;
}

/*
 * cglobalinit()/cglobalinitlist(): a global's `= zelist` initializer
 * (parl.y's zinit/zelist - `{1,2,3}`-shaped list literals, not just a
 * lone constant). For types this backend emits as real C arrays of
 * scalars/pointers, a brace list is fine - gcc lays it out. For
 * aggr/adt/union (and arrays thereof), this file emits an opaque
 * `unsigned char b[N]` blob (see the file header): a brace list then
 * fills BYTES, so `struct { int x,y; } p = {1,2}` becomes b[0]=1,b[1]=2
 * and `p.x` reads 513. Those go through cpackwrite() instead - the same
 * member/element walk writeinit() (native.c) uses, then a flat byte
 * initializer `{b0,b1,...}`. Designated `[i]`/`.tag` forms still fatal.
 */

/*
 * First parameter of a function type's prototype (nil if none): an adt
 * method's is always its receiver, `*Adt`.
 */
static Node*
firstparam(Node *a)
{
	while(a != nil && a->type == OLIST)
		a = a->left;
	return a;
}

/*
 * adt method prototypes (<alef.h>'s Lock.lock is the runtime's
 * Lock_lock, declared in a header and defined elsewhere: C99 needs a
 * prototype before the call). A method defined in this file gets its
 * prototype from the definition; one only called here, from the call,
 * emitted by cemit_finish(). The call's type can't be trusted when the
 * definition is at hand: a method of a bound parameterized adt
 * (`Stack[int] s; s.pop()`) is called with T narrowed to int, but
 * defined once, with T polymorphic.
 */
typedef struct Protoseen Protoseen;
struct Protoseen
{
	Sym		*sym;
	char		*proto;		/* from a call, until a definition shows up */
	int		defined;
	Protoseen	*next;
};
static Protoseen *protoseen;

static Protoseen*
protolook(Sym *s)
{
	Protoseen *p;

	for(p = protoseen; p != nil; p = p->next)
		if(p->sym == s)
			return p;
	p = malloc(sizeof *p);
	p->sym = s;
	p->proto = nil;
	p->defined = 0;
	p->next = protoseen;
	protoseen = p;
	return p;
}

/* `rt name(plist);` for an adt method, or nil for anything else */
static char*
cmethodprotostr(Sym *s, Type *rt, Node *plist)
{
	Node *a;
	char *buf;
	size_t len;
	FILE *pf;
	int first;

	if(rt == nil)
		return nil;
	a = firstparam(plist);
	if(a == nil || a->t == nil || a->t->type != TIND || a->t->next == nil ||
	   a->t->next->type != TADT)
		return nil;
	/* Built aside: naming the parameter types may itself emit
	 * typedefs into tout, which must land before this line. */
	pf = open_memstream(&buf, &len);
	fprintf(pf, "%s %s(", ctypename(rt), csym(s->name));
	first = 1;
	cparams(pf, plist, &first);
	if(first)
		fputs("void", pf);
	fputs(");\n", pf);
	fclose(pf);
	return buf;
}

static void
cmethodproto(Node *l)
{
	Protoseen *p;
	char *buf;

	if(l->t == nil || l->t->type != TFUNC || l->t->proto == nil)
		return;
	buf = cmethodprotostr(l->sym, l->t->next, l->t->proto->left);
	if(buf == nil)
		return;
	p = protolook(l->sym);
	if(p->defined || p->proto != nil)
		free(buf);
	else
		p->proto = buf;
}

/* cemit_func(): the definition's own prototype, ahead of every call */
static void
cmethoddef(Sym *s, Type *rt, Node *plist)
{
	Protoseen *p;
	char *buf;

	buf = cmethodprotostr(s, rt, plist);
	if(buf == nil)
		return;
	p = protolook(s);
	if(!p->defined)
		fputs(buf, tout);
	p->defined = 1;
	free(buf);
}

static int
isblobagg(Type *t)
{
	return t != nil && ((1<<t->type) & (MAGGREGATE|MUNION|MADT)) != 0;
}

/* True when ctypename() would give a blob (or an array of blobs). */
static int
needsbytepack(Type *t)
{
	if(t == nil)
		return 0;
	if(isblobagg(t))
		return 1;
	if(t->type == TARRAY)
		return needsbytepack(t->next);
	return 0;
}

static String*
cstrlit(Node *n)
{
	String *s;

	if(n == nil)
		return nil;
	if(n->type == OADDR)
		n = n->left;
	if(n->type != ONAME)
		return nil;
	for(s = strdat; s; s = s->next)
		if(s->n.sym == n->sym)
			return s;
	return nil;
}

static int
ischartype(Type *t)
{
	return t != nil && (t->type == TCHAR || t->type == TSCHAR);
}

/*
 * Pack a constant initializer into base[0..t->size) using Alef member
 * offsets. Returns 0 on success; -1 if an element needs a reloc/address
 * this path cannot represent as static bytes.
 */
static int
cpackwrite(Node *init, unsigned char *base, Type *t)
{
	Node **ilist, *elt, *e;
	Type *comt;
	String *s;
	long ival, dx, i, ncopy;
	int cnt;
	double dv;
	float sv;

	if(init == nil || t == nil || t->size <= 0)
		return 0;

	if(init->type == OILIST){
		veccnt = 0;
		listcount(init->left, nil);
		ilist = malloc(sizeof(Node*)*(veccnt ? veccnt : 1));
		veccnt = 0;
		listcount(init->left, ilist);
		cnt = veccnt;

		if(t->type == TARRAY){
			if(cnt == 1 && cstrlit(ilist[0]) != nil && ischartype(t->next)){
				int r = cpackwrite(ilist[0], base, t);
				free(ilist);
				return r;
			}
			dx = 0;
			for(i = 0; i < cnt; i++){
				elt = ilist[i];
				if(elt != nil && elt->type == OINDEX) {
					/* `[i] v`: continue from element i */
					if(elt->left == nil || elt->left->type != OCONST)
						goto bad;
					dx = elt->left->ival;
					if(dx < 0 || (dx+1)*t->next->size > t->size)
						goto bad;
					elt = elt->right;
				}
				if(cstrlit(elt) != nil && t->next->type == TARRAY &&
				   ischartype(t->next->next)){
					if(cpackwrite(elt, base + dx*t->next->size, t->next) < 0)
						goto bad;
					dx++;
					continue;
				}
				if(cpackwrite(elt, base + dx*t->next->size, t->next) < 0)
					goto bad;
				dx++;
			}
		}else{
			comt = t->next;
			while(isanonbf(comt))
				comt = comt->member;
			for(i = 0; i < cnt; i++){
				elt = ilist[i];
				if(elt != nil && elt->type == OINDEX){
					Sym *isym = elt->sym;
					comt = t->next;
					while(comt != nil){
						if(comt->tag != nil &&
						   strcmp(comt->tag->name, isym->name) == 0)
							break;
						comt = comt->member;
					}
					if(comt == nil)
						goto bad;
					elt = elt->left;
				}
				if(comt == nil)
					break;
				if(cpackwrite(elt, base + comt->offset, comt) < 0)
					goto bad;
				for(;;){
					comt = comt->member;
					if(comt == nil || (comt->type != TFUNC && !isanonbf(comt)))
						break;
				}
			}
		}
		free(ilist);
		return 0;
	bad:
		free(ilist);
		return -1;
	}

	if(t->type == TARRAY && (s = cstrlit(init)) != nil){
		ncopy = s->len < t->size ? s->len : t->size;
		memcpy(base, s->string, (size_t)ncopy);
		return 0;
	}

	while(init != nil && init->type == OCONV)
		init = init->left;
	if(init == nil)
		return 0;

	/* Address / function designators need a reloc - not packable here. */
	if(init->type == OADDR ||
	   (init->type == ONAME && init->t != nil && init->t->type == TFUNC))
		return -1;
	if(init->type == ONAME && cstrlit(init) == nil)
		return -1;

	e = init;
	if(e->type == OCONST && e->t != nil &&
	   (e->t->type == TFLOAT || e->t->type == TSFLOAT)){
		dv = e->fval;
		if(t->type == TSFLOAT || t->size == 4){
			sv = (float)dv;
			memcpy(base, &sv, 4);
		}else if(t->size >= 8){
			memcpy(base, &dv, 8);
		}else
			return -1;
		return 0;
	}
	if(e->type != OCONST)
		return -1;
	ival = e->ival;
	if(t->bitw != 0 && t->bitw != BFZERO){
		unsigned long w, mask;

		w = 0;
		memcpy(&w, base, (size_t)t->size);
		mask = t->bitw >= 64 ? ~0UL : (1UL << t->bitw) - 1;
		mask <<= t->bitpos;
		w = (w & ~mask) | (((unsigned long)ival << t->bitpos) & mask);
		memcpy(base, &w, (size_t)t->size);
		return 0;
	}
	memcpy(base, &ival, (size_t)t->size);
	return 0;
}

/*
 * Packed bytes shaped like t's C type, so every brace level is there
 * (no -Wmissing-braces): a blob is `struct { unsigned char b[N]; }`,
 * hence `{{...}}`, and an array of them one `{...}` per dimension.
 */
static void
cemitbytes(FILE *f, unsigned char *base, Type *t)
{
	long i, n;

	if(t->type == TARRAY && t->next != nil && t->next->size > 0) {
		n = t->size / t->next->size;
		fputc('{', f);
		for(i = 0; i < n; i++){
			if(i)
				fputc(',', f);
			cemitbytes(f, base + i*t->next->size, t->next);
		}
		fputc('}', f);
		return;
	}
	fputs("{{", f);
	for(i = 0; i < t->size; i++){
		if(i)
			fputc(',', f);
		fprintf(f, "%d", base[i]);
	}
	fputs("}}", f);
}

static void
cglobalinitlist(FILE *f, Node *n, Type *elem)
{
	if(n == nil)		/* `{ 1, 2, }`: a trailing comma leaves an empty tail */
		return;
	if(n->type == OLIST) {
		cglobalinitlist(f, n->left, elem);
		if(n->right != nil) {
			fputc(',', f);
			cglobalinitlist(f, n->right, elem);
		}
		return;
	}
	cglobalinit(f, n, elem);
}

/* `char s[8] = "ab";`: the literal's bytes, not its address */
static int
cstrarray(FILE *f, Node *init, Type *t)
{
	String *s;
	long i, n;

	if(t == nil || t->type != TARRAY || t->next == nil ||
	   (t->next->type != TCHAR && t->next->type != TSCHAR))
		return 0;
	while(init != nil && (init->type == OCONV || init->type == OADDR))
		init = init->left;
	if(init == nil || init->type != ONAME)
		return 0;
	for(s = strdat; s; s = s->next)
		if(s->n.sym == init->sym)
			break;
	if(s == nil)
		return 0;
	n = t->size > 0 && t->size < s->len ? t->size : s->len;
	fputc('{', f);
	for(i = 0; i < n; i++)
		fprintf(f, "%d,", (unsigned char)s->string[i]);
	fputc('}', f);
	return 1;
}

static void
cglobalinit(FILE *f, Node *n, Type *t)
{
	unsigned char *buf;

	if(n->type == OINDEX) {
		/* `[i] v` (Alef) / `[i] = v` (C99): a sparse array element */
		if(n->left == nil || n->left->type != OCONST || n->sym != nil)
			fatal("C backend: array index in an initializer must be constant");
		fprintf(f, "[%lld]=", (long long)n->left->ival);
		n = n->right;
	}

	/*
	 * Opaque blob aggregates (and arrays of them): pack by Alef layout
	 * so `{1,2}` becomes the member bytes, not b[0]/b[1].
	 */
	if(needsbytepack(t)){
		buf = malloc((size_t)t->size);
		memset(buf, 0, (size_t)t->size);
		if(cpackwrite(n, buf, t) == 0){
			cemitbytes(f, buf, t);
			free(buf);
			return;
		}
		free(buf);
		fatal("C backend: non-constant aggregate initializer");
	}

	/* `{ 9 }` for a scalar (`[2] { 9 }`): C warns about the braces */
	while(n->type == OILIST && n->left != nil && n->left->type != OLIST &&
	      t != nil && t->type != TARRAY && !isblobagg(t))
		n = n->left;
	if(n->type == OILIST) {
		fputc('{', f);
		cglobalinitlist(f, n->left, t != nil && t->type == TARRAY ? t->next : nil);
		fputc('}', f);
		return;
	}
	cexpr(f, n);
}

/*
 * gendata()/fungen() (codegen_c.c) call these once per top-level
 * declaration, in source order - see the file header on why every
 * complex type is emitted as an opaque byte blob rather than a real
 * struct, and parl.y's port note on OBLOCK/OLBLOCK's ->right for
 * where a function's own top-level locals come from.
 */
void
cemit_global(Node *n)
{
	int first;

	cemit_init();

	/*
	 * A pure function prototype (`void print(byte*, ...);`, no body
	 * in this file) reaches gendata() as a plain ONAME too - parl.y's
	 * `funproto()` path returns the ONAME itself, unlike a real
	 * function definition's OFUNC node, which gendata()'s own OFUNC
	 * case already skips (fungen() emitted it). Needs a real C
	 * prototype, not a data declaration.
	 */
	if(n->t->type == TFUNC) {
		/*
		 * Skip re-declaring a small set of libc functions Alef
		 * programs commonly forward-declare themselves (this
		 * project has no <alef.h> yet - see the corresponding component):
		 * this file already includes <stdlib.h>/<string.h> (see
		 * cemit_init()), whose real prototypes (size_t-based, not
		 * Alef's `int`) would otherwise conflict with a second,
		 * mismatched one emitted here.
		 */
		static char *libc[] = {
			"malloc", "free", "realloc", "calloc",
			"memcpy", "memmove", "memset", "memcmp", "memchr",
			"strlen", "strcpy", "strcmp", "strcat", "strdup",
			"strncpy", "strncmp", "strncat", "strchr", "strrchr",
			"strstr", "strspn", "strcspn", "strpbrk", "strtok",
			"strerror", "strcoll", "abort",
			nil,
		};
		int i;
		Type *rt, *p;
		int stars, wrapped;
		char buf[16], *b;

		for(i = 0; libc[i]; i++)
			if(strcmp(csym(n->sym->name), libc[i]) == 0)
				return;
		/*
		 * Everything a .l source got from <stdlib.h>/<string.h>/
		 * <stdarg.h> is already declared, with its real C types, by
		 * the same headers cemit_init() includes in the generated C:
		 * re-emitting it with Alef's types (`unsigned char*` for
		 * `char*`) conflicts (`atoi`, `strtod`, ... - regcomp.l).
		 */
		if(curfile != nil) {
			char *bn = strrchr(curfile, '/');

			bn = bn ? bn+1 : curfile;
			if(strcmp(bn, "stdlib.h") == 0 || strcmp(bn, "string.h") == 0 ||
			   strcmp(bn, "stdarg.h") == 0)
				return;
		}
		/*
		 * A function whose OWN return type is itself a function
		 * pointer (real C's `signal()` - deferred at the time
		 * the current implementation's "the implementation" callback-parameter fix went in,
		 * needed for real once this file's own gendata() started
		 * emitting External-class prototypes too: lua.h declares
		 * several this way - lua_atpanic/lua_tocfunction/
		 * lua_getallocf/lua_gethook). Same "name goes inside the
		 * function-pointer's own parens" fix as cvardecl()'s,
		 * just with this function's *own* parameter list filling
		 * that inner position instead of a bare name.
		 */
		rt = n->t->next;
		stars = 0;
		for(p = rt; p->type == TIND; p = p->next)
			stars++;
		wrapped = stars > 0 && p->type == TFUNC;
		/* an intern function's prototype must be static too */
		if(n->t->class == Internal || (n->ti != nil && n->ti->class == Internal))
			fputs("static ", fout);
		if(wrapped) {
			b = buf;
			while(stars-- > 0)
				*b++ = '*';
			*b = '\0';
			fprintf(fout, "%s (%s%s(", ctypename(p->next), buf, csym(n->sym->name));
		} else
			fprintf(fout, "%s %s(", ctypename(rt), csym(n->sym->name));
		first = 1;
		if(n->t->proto)
			cparams(fout, n->t->proto->left, &first);
		if(first)
			fputs("void", fout);
		fputs(wrapped ? "))();\n" : ");\n", fout);
		return;
	}

	/* `intern T x;` is file-local: regexec.l and rregexec.l both
	 * define an intern `sempty` */
	if(n->t->class == Internal)
		fputs("static ", fout);
	if(n->t->tls)
		fputs("__thread ", fout);
	if(n->t->alignreq > 0)	/* _Alignas / aligned(N) */
		fprintf(fout, "__attribute__((aligned(%d))) ", n->t->alignreq);
	cvardecl(fout, n->t, csym(n->sym->name));
	if(n->init) {
		fputs(" = ", fout);
		if(!cstrarray(fout, n->init, n->t))
			cglobalinit(fout, n->init, n->t);
	}
	fputs(";\n", fout);
}

/* `extern T x;`: a variable some other unit defines (gendata()). */
void
cemit_extern(Node *n)
{
	cemit_init();
	fputs(n->t->tls ? "extern __thread " : "extern ", fout);
	cvardecl(fout, n->t, csym(n->sym->name));
	fputs(";\n", fout);
}

void
cemit_func(Node *name, Node *body)
{
	Node *fn;
	int first, ismain;
	char *cname;

	cemit_init();
	fn = name->left;
	currescue = nil;
	cname = csym(name->sym->name);
	cmethoddef(name->sym, fn->t, fn->left);	/* the real signature, before any call */

	/*
	 * users_guide.md: "when a process or task returns from the function
	 * started by the proc or task statement it calls terminate
	 * implicitly" - and by the same rule, the implicit first task
	 * every program starts in (`main`) too. proc.c's trampoline
	 * already covers proc/task's own entry functions (it calls
	 * terminate() right after the user function returns, by any
	 * path); nothing wraps the *initial* call to main() the same
	 * way, so main is special-cased here instead: renamed to
	 * __alef_main, with main() itself becoming a two-line wrapper
	 * that calls it and then terminates - covering every return path
	 * (an explicit `return`, or simply falling off the end) with one
	 * piece of generated code, rather than rewriting every ORET
	 * inside main's own body.
	 */
	ismain = strcmp(cname, "main") == 0 && fn->t->type == TVOID;
	if(ismain)
		cname = "__alef_main";

	/*
	 * A function DEFINITION whose own return type is a function
	 * pointer needs the exact same fix as gendata()'s bare-
	 * prototype branch, just spelled here too (a function with a
	 * real body never reaches that other branch at all - see
	 * gendata()'s own OFUNC case) - see that branch's own note.
	 */
	{
		Type *rt, *p;
		int stars, wrapped;
		char buf[16], *b;

		rt = fn->t;
		stars = 0;
		for(p = rt; p->type == TIND; p = p->next)
			stars++;
		wrapped = stars > 0 && p->type == TFUNC;
		/* `intern`/`static` functions stay file-local (glibc's
		 * `static __inline __bswap_16` from <stdlib.h> in two units) */
		/* A static function a header defines (`static __inline
		 * __bswap_16` from glibc's <stdlib.h>) stays `static inline`.
		 * It is unused in most units, and now sits in the .c file
		 * rather than in a header, where a compiler may warn that
		 * it is unused: hence ALEF_MAYBE_UNUSED. */
		if(!ismain && fn->ti != nil && fn->ti->class == Internal)
			fputs(inbase ? "static " : "static inline ALEF_MAYBE_UNUSED ", fout);
		if(wrapped) {
			b = buf;
			while(stars-- > 0)
				*b++ = '*';
			*b = '\0';
			fprintf(fout, "%s (%s%s(", ctypename(p->next), buf, cname);
		} else
			fprintf(fout, "%s %s(", ctypename(rt), cname);
		first = 1;
		cparams(fout, fn->left, &first);
		if(first)
			fputs("void", fout);
		fputs(wrapped ? "))() " : ") ", fout);
	}
	if(latetemps != nil) {	/* temporaries typechk made after the parse */
		fputs("{\n", fout);
		clocals(fout, latetemps);
		cstmnt(fout, body);
		fputs("}\n", fout);
	} else
		cstmnt(fout, body); /* body is itself an OBLOCK - emits its own { } */
	fputs("\n", fout);

	if(ismain) {
		Node *a;

		needrt = 1;	/* terminate() below - see cemit_finish() */
		/* `void main(int argc, byte **argv)` gets the real arguments */
		a = fn->left;
		if(a != nil && a->type == OLIST)
			fputs("int main(int argc, char **argv) { "
				"__alef_main(argc, (unsigned char**)argv); terminate(0); return 0; }\n\n", fout);
		else
			fputs("int main(void) { __alef_main(); terminate(0); return 0; }\n\n", fout);
	}
}

/*
 * Every string literal the lexer saw (decl.c's strnode()) is queued
 * on the global `strdat` list, independent of whether the function/
 * global that referenced it has been emitted yet - walked once here,
 * at the very end, so declaration order never matters.
 */
static void
cstrdata(FILE *f)
{
	String *s;
	int i;

	for(s = strdat; s; s = s->next) {
		/* every literal of the unit is emitted, even one only a
		 * folded-away expression used */
		fprintf(f, "static unsigned char %s[%d] ALEF_MAYBE_UNUSED = {", csym(s->n.sym->name), s->len);
		for(i = 0; i < s->len; i++)
			fprintf(f, "%d,", (unsigned char)s->string[i]);
		fputs("};\n", f);
	}
}

void
cemit_finish(char *path)
{
	FILE *out;
	Protoseen *p;

	for(p = protoseen; p != nil; p = p->next)
		if(!p->defined && p->proto != nil)
			fputs(p->proto, tout);
	fflush(tout);
	fflush(hout);
	fflush(fout);
	fflush(pout);

	out = fopen(path, "w");
	if(out == nil)
		fatal("cemit: can't create %s: %r", path);
	/*
	 * Includes come first, ahead of even tout's typedefs: cproccall()
	 * needs AlefChan (alefrt.h) visible for a trampoline argument
	 * struct built from a channel-typed argument, and that struct's
	 * typedef has to live in tout (see cproccall()'s own note on
	 * why) - the only ordering that puts one before both is here.
	 */
	/*
	 * <stdarg.h> here is the REAL, system one (this file's own
	 * output, not include/cshim/'s stand-in - see cparse's/lex.c's
	 * own port notes on OVASTART et al.): va_start/va_arg/va_end/
	 * va_copy are emitted verbatim below, and only the real header's
	 * real compiler-magic macros/builtins give them their real
	 * meaning.
	 */
	/*
	 * alefrt.h (this project's own concurrency runtime - AlefChan,
	 * ALEF_*, terminate(), ALEFcheck) is only pulled in when this
	 * translation unit actually used one of those (needrt, set at
	 * every such emission site above - see globals.c's own note).
	 * Real, unmodified C input using none of Alef's own proc/task/
	 * chan/alt/check extensions produces plain C99 that needs
	 * nothing beyond the three real system headers below - forcing
	 * alefrt.h on it regardless would mean this compiler's own
	 * "compiles real C" claim secretly depended on a project-private
	 * header nothing outside this tree has, or even needs.
	 */
	if(needrt)
		fputs("#include <alefrt.h>\n", out);
	fputs("#include <string.h>\n#include <stdlib.h>\n#include <stdarg.h>\n\n", out);
	if(needatomic)
		fputs(atomicprelude, out);
	if(needi128)
		fputs(i128prelude, out);
	/*
	 * Alef's `byte` is unsigned char by definition, while the C
	 * library's string functions take plain `char*`: calls from Alef
	 * source (`strcpy(buf, s)` with byte* args) differ only in pointer
	 * signedness, never in representation. Declared once here instead
	 * of casting every argument.
	 */
	fputs("#if defined(__GNUC__) || defined(__clang__)\n"
		"#pragma GCC diagnostic ignored \"-Wpointer-sign\"\n"
		"#endif\n"
		/* attributes by feature test, not by compiler: each one
		 * expands to nothing where the compiler lacks it */
		"#if defined(__has_attribute)\n"
		"#if __has_attribute(unused)\n"
		"#define ALEF_MAYBE_UNUSED __attribute__((unused))\n"
		"#endif\n"
		"#if __has_attribute(musttail)\n"
		"#define ALEF_MUSTTAIL __attribute__((musttail))\n"
		"#endif\n"
		"#endif\n"
		"#ifndef ALEF_MAYBE_UNUSED\n"
		"#define ALEF_MAYBE_UNUSED\n"
		"#endif\n"
		"#ifndef ALEF_MUSTTAIL\n"
		"#define ALEF_MUSTTAIL\n"
		"#endif\n\n", out);
	fwrite(tbuf, 1, tbufsz, out);
	fwrite(hbuf, 1, hbufsz, out);
	cstrdata(out);
	fwrite(fbuf, 1, fbufsz, out);
	fwrite(pbuf, 1, pbufsz, out);
	fclose(out);
	fclose(tout);
	fclose(hout);
	fclose(fout);
	fclose(pout);
}
