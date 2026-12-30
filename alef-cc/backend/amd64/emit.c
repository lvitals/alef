/*
 * amd64 backend: the instruction stream, the unit's function and data
 * tables, data layout from IrGlobal records, and the Backend descriptor
 * (amd64.h).  It sees the IR and the compilation context only.
 */
#include "amd64.h"

Inst *sixfirst, *sixlast;

/* Unit being compiled: set by every entry point (setunit()). */
const Target *curtarget;
const CodegenOptions *curopts;

static void
sixappend(Inst *in)
{
	in->next = nil;
	if(sixlast)
		sixlast->next = in;
	else
		sixfirst = in;
	sixlast = in;
}

Inst*
sixinst(int op, int width)
{
	Inst *in;

	in = malloc(sizeof(Inst));
	memset(in, 0, sizeof(Inst));
	in->op = op;
	in->width = width;
	sixappend(in);
	return in;
}

Inst*
sixreg(int op, int width, int dstreg, int srcreg)
{
	Inst *in;

	in = sixinst(op, width);
	in->dst.type = Dreg; in->dst.reg = dstreg;
	in->src.type = Dreg; in->src.reg = srcreg;
	return in;
}

Inst*
sixconst(int op, int width, int dstreg, long ival)
{
	Inst *in;

	in = sixinst(op, width);
	in->dst.type = Dreg; in->dst.reg = dstreg;
	in->src.type = Dconst; in->src.ival = ival;
	return in;
}

/* Zero a GP register. For 32/64-bit widths, prefer XOR r32,r32 (2–3 B,
 * also clears the upper half of a 64-bit register) over MOV imm0 (5–7 B).
 * XOR clobbers flags: only use where a prior condition has already been
 * consumed (or flags are irrelevant), e.g. materializing 0/1 after a
 * branch, IDIV's unsigned RDX clear, or loading an OCONST 0 as a value. */
void
zero_gpr(int width, int reg)
{
	if(width == 4 || width == 8)
		sixreg(AXOR, 4, reg, reg);
	else
		sixconst(AMOV, width, reg, 0);
}

Inst*
sixjump(int op, long label)
{
	Inst *in;

	in = sixinst(op, 0);
	in->dst.type = Dlabel; in->dst.ival = label;
	return in;
}

Inst*
sixlabel(long label)
{
	return sixjump(ALABEL, label);
}

/*
 * Label ids - one counter for the WHOLE file now (not reset per
 * function): every function's code lands in the same Inst chain/same
 * six_encode() call (see this file's own header on why), so a call
 * from one function to another has to name a label that's still
 * unique across all of them. alefc is a fresh process per compiled
 * file, so starting at 0 and never resetting is already exactly
 * right - one file, one set of labels.
 */
long nextlabel;

long
newlabel(void)
{
	return nextlabel++;
}

/*
 * funclabel(): the label a CALL to (or the definition of) symbol `s`
 * uses - allocated lazily, the first time either a call site or the
 * function's own definition asks for it, whichever comes first in the
 * file (a forward call to a not-yet-defined function allocates the
 * label at the call; the definition reuses the SAME entry,
 * and six_encode()'s own two-pass scheme resolves the jump regardless
 * of which happened first - same mechanism a forward `if`/`while`
 * jump already relies on).
 *
 * `defined`: set by markdefined() the moment amd64_irfunc() actually
 * emits a body for this symbol (its own ALABEL). An entry that NEVER
 * gets marked - a real function called here but never defined in this
 * file - is exactly a cross-file reference: six_finish() collects
 * every such entry right before encoding and hands the list to
 * six_encode() as its own externlabel[]/externname[] (see six.h's own
 * note there), so a still-undefined label at encode time becomes a
 * real relocation instead of a hard failure - but only in object-file
 * mode (see six_finish()'s own note on path's ".o" suffix); a
 * standalone executable still can't leave any call unresolved, same
 * as before this session.
 */
/*
 * This table used to be a fixed `funcs[Maxfuncs]` whose cap was raised
 * by hand every time a bigger real input arrived (128, then 1024 for
 * Lua's separate translation units, then 8192 for vix's amalgamated
 * main.c). sqlite3.c's own amalgamation - 9.5MB of C in ONE translation
 * unit, ~11k distinct function symbols counting every libc function it
 * merely calls - clears 8192 too, and any constant picked here is just
 * the next one to be outgrown. It grows on demand instead, on the heap
 * for the same self-hosting reason data[]'s own note (below) explains:
 * a fixed array big enough for a real amalgamation is itself part of
 * THIS file's global data, so the bound would have to exceed its own
 * size for this backend to still compile through itself.
 *
 * `symnext`/`namenext` chain the two hash indexes below. Every lookup
 * here was a linear scan over the whole table - unnoticeable at 128
 * entries, quadratic at sqlite3.c's, and definedhere() in particular is
 * called once per symbol operand by asm6.c's gotrewrite(), which turns
 * "slow" into "does not finish".
 */
Funcent *funcs;
int nfuncs;
static int funcscap;
static int *funcnamehash;	/* name -> funcs[] index, via namenext */
static int *funcbylabel;	/* label id -> funcs[] index, -1 = not a function */

/*
 * Both growable tables here (funcs[] above, globals[] below) index
 * themselves the same way: a bucket array of `Tabload` slots per entry
 * holding the head funcs[]/globals[] index of each chain, the chain
 * itself threaded through an `int` field inside the entries. No
 * separate node allocation, and a rehash is just a walk of the entries
 * that already exist. Capacities stay powers of two so a bucket index
 * is a mask rather than a division.
 */
enum { Tabload = 2, Tabinit = 1024 };

static ulong
namehash(const char *s)
{
	ulong h;

	h = 5381;
	for(; *s != '\0'; s++)
		h = h*33 + (uchar)*s;
	return h;
}

static void*
growtab(void *tab, int *cap, int n, long entsize, char *what)
{
	if(n < *cap)
		return tab;
	*cap = *cap != 0 ? *cap * 2 : Tabinit;
	tab = realloc(tab, (long)*cap * entsize);
	if(tab == nil)
		fatal("native backend: out of memory for %d %s in one file", *cap, what);
	return tab;
}

/* A fresh, all-empty bucket array of the right size for `cap` entries. */
static int*
newbuckets(int *buckets, int cap)
{
	int i, nb;

	nb = cap * Tabload;
	buckets = realloc(buckets, (long)nb * sizeof(int));
	if(buckets == nil)
		fatal("native backend: out of memory for a %d-bucket symbol index", nb);
	for(i = 0; i < nb; i++)
		buckets[i] = -1;
	return buckets;
}

static void
funcsindex(int i)
{
	int nb, h;
	long l;

	if(funcbylabel == nil){
		funcbylabel = malloc((long)Maxlabels * sizeof(int));
		if(funcbylabel == nil)
			fatal("native backend: out of memory for a %d-label index", Maxlabels);
		for(l = 0; l < Maxlabels; l++)
			funcbylabel[l] = -1;
	}
	if(funcs[i].label >= 0 && funcs[i].label < Maxlabels)
		funcbylabel[funcs[i].label] = i;
	nb = funcscap * Tabload;
	h = (int)(namehash(funcs[i].name) & (nb - 1));
	funcs[i].namenext = funcnamehash[h];
	funcnamehash[h] = i;
}

static void
growfuncs(void)
{
	int i;

	if(nfuncs < funcscap)
		return;
	funcs = growtab(funcs, &funcscap, nfuncs, sizeof funcs[0], "functions");
	funcnamehash = newbuckets(funcnamehash, funcscap);
	for(i = 0; i < nfuncs; i++)
		funcsindex(i);
}

int
funcbyname(const char *name)
{
	int i, nb;

	if(funcscap == 0)
		return -1;
	nb = funcscap * Tabload;
	for(i = funcnamehash[namehash(name) & (nb - 1)]; i >= 0; i = funcs[i].namenext)
		if(strcmp(funcs[i].name, name) == 0)
			return i;
	return -1;
}

/* The funcs[] entry whose label is `id`, or -1 if `id` is an ordinary
 * jump/statement label rather than a function's own. */
int
labelfunc(long id)
{
	if(funcbylabel == nil || id < 0 || id >= Maxlabels)
		return -1;
	return funcbylabel[id];
}

/*
 * One (label, source line) pair per recorded line, for real DWARF
 * line-number info (objfmt/dwarf.h) - this session's own real trigger: a
 * vix miscompilation investigation blocked on "which function"
 * (objfmt/elf64.h's own Elf64Sym addition) and then again on "which
 * LINE" (this). `label`, like every other label in this file, gets
 * translated to a real final offset by the SAME six_encode() call
 * that resolves everything else (labeloff[], six_object()'s/
 * six_finish()'s own pattern) - never resolved here, this file only
 * ever emits the marker and remembers which srcline it stands for.
 * One entry per IR source line (not per
 * expression: real per-expression DWARF needs real column info and a
 * lot more bookkeeping this session's own scope doesn't cover, see
 * objfmt/dwarf.h's own note), so `gdb break file.c:N`/a backtrace names
 * the right function AND line, even if not the exact sub-expression.
 * Sized like Maxlabels - "real file, not a first vertical slice" (same
 * reasoning that one already gives). Still a fixed cap, unlike funcs[]/
 * globals[]: overflowing it only costs line-table entries past the cap
 * (recordline() returns instead of faulting), never correctness of the
 * code itself.
 *
 * `linetab`, like `data` just above, is malloc()ed lazily rather than
 * a `static struct {...} linetab[Maxlinetab]` fixed array: the exact
 * same self-hosting-through-itself gap `data`'s own note explains -
 * this array is itself part of THIS FILE's global data, so a static
 * shape big enough to hold real per-line debug info (Maxlinetab-sized)
 * alone already exceeds what this file can carry once this backend
 * compiles itself.
 */
Lineent *linetab;
int nlinetab;

void
recordline(long srcline)
{
	srcline = unitline(srcline, curopts->source);
	if(srcline <= 0)
		return;
	if(linetab == nil)
		linetab = malloc(Maxlinetab * sizeof linetab[0]);
	if(nlinetab >= Maxlinetab)
		return;
	/* A run of IR instructions on the SAME source line (a statement,
	 * or a one-line if/loop body) would otherwise cost one real ALABEL per
	 * statement for zero new information - skip it when the line
	 * hasn't actually changed since the last recorded one. */
	if(nlinetab > 0 && linetab[nlinetab-1].srcline == srcline)
		return;
	linetab[nlinetab].label = newlabel();
	linetab[nlinetab].srcline = (int)srcline;
	sixlabel(linetab[nlinetab].label);
	nlinetab++;
}

long
funclabel(const char *name)
{
	int i;

	i = funcbyname(name);
	if(i >= 0)
		return funcs[i].label;
	growfuncs();
	funcs[nfuncs].name = strdup((char*)name);
	if(funcs[nfuncs].name == nil)
		fatal("native backend: out of memory");
	funcs[nfuncs].label = newlabel();
	funcs[nfuncs].defined = 0;
	funcs[nfuncs].global = 0;
	funcsindex(nfuncs);
	return funcs[nfuncs++].label;
}

/*
 * A DATA-segment slot that needs SOME OTHER symbol's own final,
 * absolute address written into it, where that address isn't known
 * yet at the point the slot itself is written (`six_global()`/
 * `writeinit()` time, well before either `six_encode()`'s own two-pass
 * label resolution runs OR - once this is compiled as part of a real
 * multi-file link - alef-ld decides where this file's own code/data
 * segments actually land). Two real, separate reasons a slot ends up
 * queued here instead of getting an immediate value baked in directly
 * (`RelocFunc`/`RelocData` - `kind`, below):
 *
 *   - `RelocFunc`: the address is a real FUNCTION's own (`{"__gc",
 *     boxgc}`, a `luaL_Reg`-shaped table entry - lauxlib.c's own real
 *     trigger, unmodified Lua 5.4) - a CODE address, only known once
 *     `six_encode()` finishes its own two-pass label resolution
 *     (`labeloff[]`), never available at `writeinit()` time regardless
 *     of single- or multi-file compilation.
 *   - `RelocData`: the address is another GLOBAL VARIABLE's or STRING
 *     LITERAL's own (`writeinit()`'s own `globalinitval()`-driven
 *     element case, `six_global()`'s own scalar `char *p = "text";`
 *     case) or a FLOAT CONSTANT's own synthetic one (`floataddr()`,
 *     below) - a DATA address, actually known immediately in a
 *     SINGLE-file build (globaladdr()/stringaddr() bake it in
 *     directly there, unchanged) but NOT anymore once `nativeobjmode`
 *     is set (globl.h's own note): `Elf64DataBase` is only this
 *     file's own real final base for the FIRST file alef-ld ever links -
 *     found building lua/'s own real multi-file link (the current implementation).
 *
 * `dataoff`: the byte offset into `data[]` holding the (zero, for now)
 * placeholder. `six_finish()` (standalone executable - resolves each
 * one directly: `RelocFunc` via `Elf64Base + elf64hdrsize(...) +
 * labeloff[funclabel]`, exactly like ALEAPC's own runtime computation
 * of the same address; `RelocData` via the same `Elf64DataBase +
 * globaloff(sym, ..., nil, ...)` sum `globaladdr()` itself computes -
 * both just baked into `data[]` ahead of time instead of computed by a
 * real instruction) and `six_object()` (.o file - no code OR data
 * layout decided yet at all until alef-ld eventually merges every object
 * file, so EITHER kind becomes a real `Obj6Reloc`, `section =
 * Obj6Data` (the SLOT's own section - always Data here, regardless of
 * which kind of address it holds - obj6.h's own format already
 * anticipated exactly this) each resolve these differently, right
 * before writing their own final output.
 */
/*
 * Bumped from the original 256 - vix/'s own real, unmodified trigger
 * (a large, single-file amalgamated build - main.c's own note):
 * dozens of real static tables (Lua bindings, keymaps, command
 * definitions, digraphs, ...) each contributing several
 * function-pointer/string-literal addresses apiece easily clears 256
 * well before reaching the end of the file. `orelocs[]`'s own note
 * (six_object(), further down) already sized its own stack frame with
 * headroom for growing this - a plain, static `datarelocs[]` (just
 * below) besides, so the real cost of a bigger bound here is trivial
 * either way.
 */
/*
 * `ti` (Tinfo*): a RelocData entry can point at a NAMED GLOBAL's own
 * address (globalinitval()'s ONAME branch, `luaT_typenames_`'s own
 * `udatatypename` element - see its own note), not just a string
 * literal's always-unique synthetic Sym (six_global()'s `s->n.sym`
 * call site) - same (Sym*,Tinfo*) disambiguation globals[]'s own note
 * already documents for every OTHER same-file symbol reference,
 * needed here too so six_object()'s own emission (below) can look up
 * the SAME per-slot exported name globalname() resolves everywhere
 * else, instead of risking the identical same-named-local-statics
 * collision one level removed (through another global's initializer
 * rather than a function body's own code). `nil` here (both existing
 * RelocFunc call sites, and the string-literal RelocData one) means
 * exactly what it already means throughout this file: already unique
 * by Sym* alone, no second key needed.
 */
Datareloc *datarelocs;
int ndatarelocs;
static int capdatarelocs;

/*
 * `addend`: added to `sym`'s own resolved address once it's finally
 * known - `globalinitval()`'s own new note (below) has the full real
 * trigger (`&vix_modes[VIX_MODE_VISUAL]`, the address of an ELEMENT
 * within a global array, not the whole array's own address). 0 for
 * every other real caller (a plain named global's or function's own
 * address, offset 0 into itself).
 */
static int tlsmode;	/* laying out a thread-local IrGlobal */

static void
queuedatareloc(long dataoff, char *name, int kind, long addend)
{
	if(tlsmode)
		fatal("an address in a thread-local variable's initializer ('%s') is not supported",
			name);
	if(ndatarelocs >= capdatarelocs) {
		/* -fsanitize= records alone hold an address or three each */
		capdatarelocs = capdatarelocs ? 2*capdatarelocs : 4096;
		datarelocs = realloc(datarelocs, capdatarelocs * sizeof datarelocs[0]);
		if(datarelocs == nil)
			fatal("native backend: out of memory for data relocations");
	}
	datarelocs[ndatarelocs].dataoff = dataoff;
	datarelocs[ndatarelocs].name = strdup(name);
	datarelocs[ndatarelocs].kind = kind;
	datarelocs[ndatarelocs].addend = addend;
	ndatarelocs++;
}

void
markdefined(const char *name, int isglobal)
{
	int i;

	i = funcbyname(name);
	if(i >= 0){
		funcs[i].defined = 1;
		funcs[i].global = isglobal;
	}
}

/*
 * Whether a real, top-level DEFINITION (this file genuinely has bytes
 * for it - the only time any of this function's callers ever run: a
 * bare, storage-less declaration like `extern int x;` never reaches
 * six_global() at all, and a bare function prototype returns early in
 * six_global() itself before ever calling markdefined() - see its own
 * header) should be exported (obj6.h's own Obj6Sym.global, real C's
 * ordinary/`extern` linkage - the object-file "another file is allowed
 * to reference this by name" flag alef-ld's own duplicate/undefined-symbol
 * checks depend on) - found the hard way, linking real, unmodified Lua
 * 5.4 through alef-ld for the first time (this session's own new tool):
 * `lua_pushstring`, `lua_checkstack`, and every other real `LUA_API`
 * function came back `global=0` in their own object file despite being
 * genuinely exported C functions liblua.a's OTHER files (lauxlib.c,
 * lbaselib.c, ...) - and lua.c itself - really do call by name.
 * `LUA_API` (luaconf.h) expands to plain `extern` on Linux - so every
 * one of lapi.c's own function DEFINITIONS reads `extern int
 * lua_pushstring (...) { ... }` (`extern` directly on a real body, not
 * just a prototype) - real C treats a leading `extern` on an actual
 * definition as entirely redundant, identical to no storage class
 * specifier at all (ordinary external linkage either way) - but this
 * compiler's own `sclass` grammar unconditionally maps a bare `extern`
 * token to storage class `External` (`sclass Textern { $$ = External;
 * }`), never promoting it back to `Global` for this "real definition,
 * superfluous extern" shape the way decl.c's own newtype() already
 * does for the SEPARATE case of an earlier bare `extern` declaration
 * followed by a later real definition (`i->class == External && t->
 * class == Global) { i->class = Global; ...}` there) - so `t->class ==
 * Global` alone, everywhere this file used it as its own "is this
 * exported" test, silently missed this whole shape. Only `Internal`
 * (real C `static`) should ever opt OUT of export - `External`, once
 * something reaching here really does have a body/real storage, means
 * exactly the same thing as `Global` does.
 */

/*
 * globaloff(): the data-segment counterpart of funclabel() above -
 * every real global variable (six_global(), below), string literal
 * (decl.c's strnode() - see six_global()'s own note on why those
 * reach here too), or reference to either (an IR ADDRESS) gets/reuses a fixed byte offset into
 * `data[]` the first time any of those is seen, whichever comes first
 * in the file (same "lazy, whichever asks first wins" reasoning as
 * funclabel() - a function reading a global declared later in the
 * same file is completely ordinary C). Unlike a label's offset (only
 * known after six_encode() finishes walking the whole Inst chain), a
 * global's own offset - and so its real, final absolute address,
 * Elf64DataBase+offset - is fully decided the moment it's assigned:
 * nothing about how the CODE gets encoded later can ever change where
 * a global lands, so every Dabs operand below bakes in a real,
 * correct, final address immediately, no two-pass resolution needed
 * the way jumps/calls do.
 *
 * `bytes`, when non-nil, is copied into the slot - on FIRST sight this
 * is the initializer being laid down for real; on a REPEAT sight (an
 * earlier forward reference already reserved this exact slot, zero-
 * filled, before the real declaration/initializer was reached) it
 * overwrites that placeholder with the real content instead of being
 * silently dropped - six_global() relies on this to stay correct
 * regardless of which comes first.
 *
 * Only 4/8-byte scalars and byte blobs (a global's own raw content -
 * used for both a plain array-of-char and a string literal's own
 * storage, see six_global()) are supported - a real `{...}`-list
 * initializer (more than one distinct value, e.g. an array of several
 * ints, or of POINTERS to several different strings - each needing
 * its own relocation against a different global's address) needs more
 * than one call here and isn't wired up from six_global() yet.
 */
/*
 * `global` (below, on each entry): whether this symbol has real C
 * `extern`/plain (non-`static`) linkage - decided by whichever call
 * actually FIRST creates the entry. six_global() (a real declaration -
 * it always knows n->t->class, Global vs Internal) passes the true
 * answer; globaladdr()/stringaddr() (a mere REFERENCE, possibly to a
 * global declared LATER in this same file - see this function's own
 * note above on why that's ordinary C, and why the reference can run
 * first) pass 1 (assume exported) since they have no class of their
 * own to go on - six_global() later clears `global` when the real
 * definition is `static` (Internal). Leaving a static over-exported
 * used to look "harmless" until two TUs both exported the same name.
 */
/*
 * Neither the entry count nor the byte size of a translation unit's
 * data has a fixed cap anymore. Both used to (128/4096 originally,
 * 8192/4MB after bison-generated parser tables and vix's amalgamated
 * main.c outgrew that), and sqlite3.c's own amalgamation outgrows
 * 8192 entries in turn - roughly 25k globals, counting every string
 * literal, which reaches here through the same path a real variable
 * does (see six_global()'s own note). globals[] grows like funcs[]
 * does, and the three data blobs below grow with growseg().
 *
 * `Datainit`: where a blob starts before any growth. Deliberately
 * small - most real files never come near even this, and doubling gets
 * to a big one in a handful of realloc()s.
 */
enum { Datainit = 1<<16 };
/*
 * One entry per data object, keyed by its IR name - unique in the unit:
 * the lowering already gives every `static` its own (`.static.x.N`), so
 * two functions' same-named local statics are two entries.  The name is
 * also the object-file symbol and every relocation's target.
 */
Globalent *globals;
int nglobals;
static int globalscap;
static int *globalnamehash;	/* name -> globals[] index, via namenext */


/*
 * globalsindex() runs only AFTER globalsetname() has filled in `name`
 * for this entry, so the name bucket is never chained on a nil key -
 * that ordering is what every insertion site below follows.
 */
static void
globalsindex(int i)
{
	int nb, h;

	nb = globalscap * Tabload;
	h = (int)(namehash(globals[i].name) & (nb - 1));
	globals[i].namenext = globalnamehash[h];
	globalnamehash[h] = i;
}

static void
growglobals(void)
{
	int i;

	if(nglobals < globalscap)
		return;
	globals = growtab(globals, &globalscap, nglobals, sizeof globals[0],
		"global variables");
	globalnamehash = newbuckets(globalnamehash, globalscap);
	for(i = 0; i < nglobals; i++)
		globalsindex(i);
}

/* Head of the bucket holding every entry declared against `s`. */
static int
globalnamebucket(const char *name)
{
	if(globalscap == 0)
		return -1;
	return globalnamehash[namehash(name) & (globalscap * Tabload - 1)];
}

int
globalbyname(const char *name)
{
	int i;

	for(i = globalnamebucket(name); i >= 0; i = globals[i].namenext)
		if(strcmp(globals[i].name, name) == 0)
			return i;
	return -1;
}

/* Whether this object file defines thread-local `name` itself. */
int
tlsdefinedhere(char *name)
{
	int i;

	i = globalbyname(name);
	return i >= 0 &&
		(globals[i].section == Obj6Tdata || globals[i].section == Obj6Tbss);
}
/*
 * `unsigned char *data`, grown on demand by growseg() - not
 * `static unsigned char data[Maxdata]` (this file's own original
 * shape) - a real, confirmed gap self-hosting this project's own
 * compiler through itself (Makefile.alef): a FIXED-SIZE static array
 * here is itself `Maxdata` bytes of THIS FILE's own global data, so
 * compiling this backend through itself can never
 * genuinely fit unless `Maxdata` were raised past its OWN size (plus
 * every other global here) - a bound that keeps this file's own
 * requirement growing in lockstep with whatever it's raised to,
 * never satisfiable for any finite constant. Heap memory doesn't
 * count against a file's own static/global data segment size at all,
 * so a malloc'd buffer sidesteps the self-reference entirely instead
 * of chasing an ever-larger constant.
 *
 * Uninitialized globals in object mode (`.o`) go to BSS (`bsslen`, no
 * payload) instead of writing zeros into `data[]` — see bssoff().
 * String literals and reloc-free `const` aggregates go to RODATA
 * (`rodata`/`rodatalen`, Obj6Rodata) in object mode — see rodataoff().
 */
unsigned char *data;
long datalen;
static long datacap;
long bsslen;
unsigned char *rodata;
long rodatalen;
static long rodatacap;
/*
 * Thread-local variables (__thread / _Thread_local): amd64_irglobal()
 * lays one out with data/datalen/bsslen swapped for these (tlsmode), so
 * globaloff()/bssoff() mark it Obj6Tdata/Obj6Tbss; code reaches it
 * through __alef_tlsaddr() (irtlsaddr()).
 */
unsigned char *tdata;
long tdatalen;
static long tdatacap;
long tbsslen;

/*
 * Make room for `need` bytes in one of the three data blobs. Every byte
 * past the old capacity reads as zero, which the writers here rely on:
 * a slot reserved but never written (a forward reference, a partly
 * initialized aggregate) has to come out zero-filled, exactly as it did
 * when the whole blob was one big memset() at startup.
 *
 * A grown blob moves, so callers must always go through the `data` /
 * `rodata` / `tdata` variables rather than caching the pointer - which
 * also means amd64_irglobal()'s data/tdata swap stays correct: it swaps
 * whatever pointer (and capacity) is current at the time.
 */
static unsigned char*
growseg(unsigned char *seg, long *cap, long need, char *what)
{
	long c;

	c = *cap != 0 ? *cap : Datainit;
	while(c < need)
		c *= 2;
	if(c == *cap)
		return seg;
	seg = realloc(seg, c);
	if(seg == nil)
		fatal("native backend: out of memory for %ld bytes of %s", c, what);
	memset(seg + *cap, 0, c - *cap);
	*cap = c;
	return seg;
}

/* A new entry for `name`, at `off` in `section`. */
static long
newglobal(const char *name, long off, long size, int isglobal, int section)
{
	growglobals();
	globals[nglobals].name = strdup((char*)name);
	if(globals[nglobals].name == nil)
		fatal("native backend: out of memory");
	globals[nglobals].offset = off;
	globals[nglobals].size = size;
	globals[nglobals].global = isglobal;
	globals[nglobals].section = section;
	globalsindex(nglobals);
	return globals[nglobals++].offset;
}

/* New space in `section` (bytes nil: zeros); its offset. */
static long
place(int section, long size, long align, void *bytes)
{
	long off;

	switch(section){
	case Obj6Bss:
	case Obj6Tbss:
		off = (bsslen + align - 1) & ~(align - 1);
		bsslen = off + size;
		return off;
	case Obj6Rodata:
		off = (rodatalen + align - 1) & ~(align - 1);
		rodata = growseg(rodata, &rodatacap, off + size, "read-only data");
		if(bytes)
			memcpy(rodata+off, bytes, size);
		rodatalen = off + size;
		return off;
	}
	off = (datalen + align - 1) & ~(align - 1);
	data = growseg(data, &datacap, off + size,
		tlsmode ? "thread-local data" : "global data");
	if(bytes)
		memcpy(data+off, bytes, size);
	datalen = off + size;
	return off;
}

/*
 * Storage for `name` in `section`, `bytes` its contents (nil: zeros, or
 * just a reservation).  An entry an earlier reference or tentative
 * declaration made is where the definition goes.  In an object every
 * reference is symbolic, so a definition may move such an entry to its
 * own section or a larger size; a standalone image has baked the address
 * into code already, so there the definition must fit in place.
 */
static long
defineglobal(const char *name, int section, long size, long align, void *bytes,
	int isglobal)
{
	int i, bss;

	i = globalbyname(name);
	if(i < 0)
		return newglobal(name, place(section, size, align, bytes), size,
			isglobal, section);
	if(!isglobal)
		globals[i].global = 0;
	bss = section == Obj6Bss || section == Obj6Tbss;
	if(globals[i].size >= size && (bytes == nil || globals[i].section == section)){
		if(bytes)
			memcpy((section == Obj6Rodata ? rodata : data) + globals[i].offset,
				bytes, size);
		return globals[i].offset;
	}
	if(!curopts->object)
		fatal("native backend: '%s' is defined larger than an earlier reference "
			"laid it out - compile to an object (-o *.o) and link with alef-ld",
			name);
	if(bss && globals[i].section != Obj6Bss && globals[i].section != Obj6Tbss)
		section = globals[i].section;	/* zeros where it already is */
	globals[i].offset = place(section, size, align, bytes);
	globals[i].section = section;
	globals[i].size = size;
	return globals[i].offset;
}

static long
bssoff(const char *name, long size, long align, int isglobal)
{
	return defineglobal(name, tlsmode ? Obj6Tbss : Obj6Bss, size, align, nil, isglobal);
}

static long
rodataoff(const char *name, long size, long align, void *bytes, int isglobal)
{
	return defineglobal(name, Obj6Rodata, size, align, bytes, isglobal);
}

long
globaloff(const char *name, long size, long align, void *bytes, int isglobal)
{
	return defineglobal(name, tlsmode ? Obj6Tdata : Obj6Data, size, align, bytes,
		isglobal);
}

static long
reserveuninit(const char *name, long size, long align, int isglobal)
{
	if(curopts->object)
		return bssoff(name, size, align, isglobal);
	return globaloff(name, size, align, nil, isglobal);
}

/*
 * The address of data this unit defines, from a function that refers to
 * it (`d`, its declaration there): a reference may come before the
 * definition, so the slot is reserved now - in DATA, where a later
 * initializer can still write its bytes.
 */
long
globaladdr(const IrGlobal *d)
{
	long a, sz;

	sz = d->size;
	a = sz >= 8 ? 8 : sz >= 4 ? 4 : sz >= 2 ? 2 : 1;
	if(d->align > (unsigned)a)
		a = d->align;
	return Elf64DataBase + globaloff(d->name, sz, a, nil, d->linkage != IR_LOCAL);
}

void
dataref(Adres *a, char *name, long addr)
{
	if(curopts->object)
		a->sym = name;
	else
		a->ival = addr;
}

/* Which function is the real ELF entry point (see six_finish()) -
 * -1 until amd64_irfunc() actually sees `void main(void)`. */
long mainlabel = -1;





/*
 * `argregs[]` values come from `x86_64.tab`'s own `.ABI CALL_INT`
 * (isa/isa_target.h's `target_abi_reg()`), not a second, hand-copied
 * literal of the same SysV register list - the implementation's own first
 * checklist item (the table-driven toolchain), "replace the AMD64
 * constants already identified... with lookups". Populated
 * once, lazily (setunit()), not as a static initializer:
 * `target_abi_reg()` isn't a compile-time constant. Safe to use its
 * return value directly as a `six.h` register operand (`Rdi`/`Rsi`/...)
 * with zero translation - target.h's own note has the real ISA-
 * encoding invariant that makes this true for every 64-bit GPR
 * `x86_64.tab` declares.
 *
 * `floatargregs[]` (SysV's XMM0-7 float-arg registers, `.ABI
 * CALL_FLOAT` in the same table) is DELIBERATELY NOT swapped yet,
 * unlike argregs[] - a real, confirmed difference found doing this
 * swap: `.REG xmm0..xmm7`'s own ARRAY POSITION in `x86_64_regs[]`
 * (what `target_abi_reg()` actually returns - `TabAbiList.regs`'s own
 * documented meaning, "indices into the arch's TabReg[] array") comes
 * AFTER every 64/32/16/8-bit GPR variant in the table's own
 * declaration order, so it does NOT equal `enc` (0-7) the way the
 * 64-bit GPR block's array position happens to (that block is
 * declared FIRST, in `enc` order). Using it as-is here would silently
 * hand `Xmm0`/`Xmm1`/... some much larger array index instead - swapping
 * this one safely needs `target_abi_reg()` (or a sibling helper) to
 * resolve by `enc` instead of array position, not done in this pass.
 */
int argregs[6];
int floatargregs[8] = { Xmm0, Xmm1, Xmm2, Xmm3, Xmm4, Xmm5, Xmm6, Xmm7 };

/*
 * Cached once by setunit(), consulted wherever this backend needs a real
 * `.tab`-declared constant instead of a hand-copied literal.  This
 * backend only ever targets amd64, so one cache is enough.
 */
const IsaTarget *NativeTarget;

/* The unit's symbol attributes and aliases: print/finish only. */
const IrModule *curunit;

/* The object-file visibility of `name`, which this unit defines. */
int
symvis(const char *name)
{
	const IrSymbolAttr *a;

	a = curunit != nil ? ir_symbol_attr_find(curunit, name) : nil;
	if(a == nil || !a->hasvisibility)
		return curopts->visibility;
	switch(a->visibility){
	case IR_VISIBILITY_HIDDEN:	return Obj6Hidden;
	case IR_VISIBILITY_PROTECTED:	return Obj6Protected;
	default:			return Obj6Default;
	}
}

int
naliases(void)
{
	const IrAlias *l;
	int n;

	n = 0;
	for(l = curunit != nil ? curunit->aliases : nil; l != nil; l = l->next)
		n++;
	return n;
}

void
setunit(const CompilationContext *c)
{
	static int done;
	const Target *t;
	int i;

	t = c->target;
	curtarget = t;
	curopts = &c->codegen;
	if(done)
		return;
	/* This file still contains the amd64 instruction selector. Refuse an
	 * unsupported target here instead of emitting valid amd64 bytes into an
	 * object that the driver later links as Z80/RISC-V. */
	if(t->arch->id != TARGET_ARCH_X86_64)
		fatal("native backend: C code generation for '%s' is not implemented",
			t->arch->name);
	NativeTarget = target_load(t->arch->name);
	if(!NativeTarget)
		fatal("native backend: no ISA tables for '%s'", t->arch->name);
	for(i = 0; i < 6; i++)
		argregs[i] = target_abi_reg(NativeTarget, "CALL_INT", i);
	done = 1;
}



/* A relocation's target is code when g's module declares it a function. */
static int
relockind(const IrGlobal *g, const char *target)
{
	return ir_function_find(g->module, target) != nil ? RelocFunc : RelocData;
}

static void
amd64_irglobal0(const IrGlobal *g)
{
	long off;
	int k, isglobal;

	isglobal = g->linkage != IR_LOCAL;
	if(!g->has_initializer) {
		off = reserveuninit(g->name, g->size, g->align, isglobal);
		USED(off);
		return;
	}
	if(curopts->object && !tlsmode && g->readonly && g->nrelocs == 0)
		off = rodataoff(g->name, g->size, g->align, g->init, isglobal);
	else
		off = globaloff(g->name, g->size, g->align, g->init, isglobal);
	for(k = 0; k < g->nrelocs; k++)
		queuedatareloc(off + g->relocs[k].offset, g->relocs[k].target,
			relockind(g, g->relocs[k].target), g->relocs[k].addend);
}

void
amd64_irglobal(const CompilationContext *c, const IrGlobal *g)
{
	unsigned char *b;
	long l;

	setunit(c);
	if(g == nil || !g->defined)
		return;
	if(!g->tls) {
		amd64_irglobal0(g);
		return;
	}
	if(!curopts->object)
		fatal("thread-local '%s' needs an object file linked by alef-ld", g->name);
	b = data; data = tdata; tdata = b;
	l = datalen; datalen = tdatalen; tdatalen = l;
	l = datacap; datacap = tdatacap; tdatacap = l;
	l = bsslen; bsslen = tbsslen; tbsslen = l;
	tlsmode = 1;
	amd64_irglobal0(g);
	tlsmode = 0;
	b = data; data = tdata; tdata = b;
	l = datalen; datalen = tdatalen; tdatalen = l;
	l = datacap; datacap = tdatacap; tdatacap = l;
	l = bsslen; bsslen = tbsslen; tbsslen = l;
}



const Backend amd64_backend = {
	TARGET_ARCH_X86_64,
	amd64_irsupports,
	amd64_irfunc,
	amd64_irglobal,
	amd64_finish,
	amd64_print,
	nil,	/* no file-scope asm yet */
	1	/* inlines */
};
