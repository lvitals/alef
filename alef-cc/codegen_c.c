/*
 * This file does not exist in Plan9-Archive/alef. It collects every
 * function this port's frontend calls that was, in the original,
 * backend-owned pure code generation - each of the four native
 * architectures (8/, k/, q/, v/) defined an identical copy, walking
 * the AST to emit Inst records (machine instructions and static
 * data) directly into a Plan 9 object file. This project's backend
 * targets C99 instead (see the corresponding component/the project's design for why);
 * the functions below are this port's own real entry points into
 * that C99 backend - the actual text emission lives in cemit.c
 * (genuinely new code, no per-architecture original to port), kept
 * separate from this file's job of documenting how each hook maps to
 * its native-backend original.
 *
 * Where a function mixed real type-checking with emission in the
 * original (doinit()/sinit() in init.c is the main example), only
 * the emission half lives here - the type-checking stayed in its
 * original, ported file.
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include <stdio.h>
#include "frontend/parl.h"
#include "y.tab.h"
#define Extern extern
#include "frontend/globl.h"
#include "cemit.h"
#include "backend/backend.h"
#include "middle/lower.h"

/*
 * init()/dynt(): the original compiler's hooks for laying down runtime
 * tables. The polymorphic type tables they filled are gone - a
 * polymorphic value carries its own type signature and size (type2.c,
 * polyshape) - and nothing else needs them here.
 */
void
init(Node *tab, Node *v)
{
	USED(tab);
	USED(v);
}

void
dynt(Node *tab, Node *ind)
{
	USED(tab);
	USED(ind);
}

void
preamble(Node *name)
{
	USED(name);
}

/*
 * fungen(): each native architecture's own sugen.c defined an
 * identical entry point, called once per function by decl.c's
 * fundecl() (queued via the parser) and pack.c's export(). It mixes
 * two concerns the original never had to separate: finishing the
 * frontend's work on the function body (iter()/typechk()/rewrite() -
 * exactly what fundecl() already does for top-level declarations, but
 * a function body can't be type-checked until the whole prototype,
 * including the return type, is known - hence the two-step dance) and
 * actually generating code for it. Only the second half is a Phase-2
 * TODO here; the first is real, needed frontend work with no
 * dependency on which backend eventually emits code, so it's ported
 * for real:
 *
 *  - iter()/typechk()/rewrite() on the body: identical to what
 *    fundecl()/parl.y's `decl` rule already does for every other
 *    declaration's initializer, just deferred until the closing `}`
 *    supplies the full statement list.
 *  - `name->left->right = body`: threads the now-checked body onto
 *    the function's OFUNC node (set up by fundecl(): `name->left` is
 *    that node, whose own `->left` is the parameter list) - internal
 *    bookkeeping other code (e.g. %P's proto printing) expects to
 *    find there.
 *  - leaveblock(): pops the parameter scope fundecl() pushed with
 *    its own enterblock() right before calling us. Without this the
 *    scope depth (Scope) leaks by one on every function - harmless
 *    for a single-function file, but wrong from the second function
 *    declaration on: fundecl() only accepts new function declarations
 *    at Scope == 0, so every function after the first would be
 *    rejected as "illegal function declaration". This is why this
 *    call survives even though everything below it is still a stub.
 *
 * Not yet ported: the "typed function has no return" diagnostic and
 * the actual Inst-stream emission (regret/assign/regfree/
 * instruction/label/resolvegoto, and the running `funentry`/`lstmnt`
 * bookkeeping they share) are all driven by the backend's own
 * `stmnt()` walk over the body - inseparable from real Phase 2 code
 * generation, unlike the three steps above.
 */
typedef struct Stash Stash;
struct Stash
{
	Node	*n;
	Node	*right;
	Stash	*next;
};
static Stash *stash;

/*
 * typechk()'s (type.c) own default case recurses into *every* node's
 * ->left and ->right generically, with no notion that OBLOCK/OLBLOCK's
 * ->right now means something different (parl.y's port note) - so a
 * plain `typechk(body, 0)` type-checks each declared local as if it
 * were an ordinary value reference, which for an array or function
 * local silently invokes type2.c's tyaddr() array-to-pointer/func-to-
 * funcptr decay *on the declaration itself* (confirmed with gdb: a
 * local `int nums[5];` came back from typechk() wrapped in a stray
 * OADDR - the exact same symptom the ivardecl fix in parl.y turned
 * out not to be the cause of). Detach every OBLOCK/OLBLOCK's ->right
 * throughout the whole body before typechk()/rewrite() touch it, and
 * put each one back immediately after - iter()/typechk()/rewrite()
 * never need to see it, and cemit_func()/clocals() read it directly
 * off the tree afterward regardless of which node it's hanging off.
 */
static void
detachlocals(Node *n)
{
	Stash *s;

	if(n == nil)
		return;
	if(n->type == OBLOCK || n->type == OLBLOCK) {
		s = malloc(sizeof(Stash));
		s->n = n;
		s->right = n->right;
		s->next = stash;
		stash = s;
		detachlocals(n->left);
		n->right = nil;
		return;
	}
	detachlocals(n->left);
	detachlocals(n->right);
}

static void
reattachlocals(void)
{
	Stash *s;

	while(stash) {
		s = stash;
		stash = s->next;
		s->n->right = s->right;
		free(s);
	}
}

/*
 * mayfall(): can control reach the closing brace of this statement?
 * Deliberately conservative - answers 1 only for shapes that clearly
 * fall through (empty body, plain statements, `if` without `else`,
 * `if/else` whose arms both fall through); loops, switch, goto/labels,
 * alt/select and calls to known no-return functions answer 0, so a
 * false "missing return" can never reject a valid program.
 */
static int
mayfall(Node *n)
{
	if(n == nil)
		return 1;

	switch(n->type) {
	case OBLOCK:
		return mayfall(n->left);
	case OLIST:
		if(n->right == nil)
			return mayfall(n->left);
		return mayfall(n->right);
	case OIF:
		if(n->right != nil && n->right->type == OELSE)
			return mayfall(n->right->left) || mayfall(n->right->right);
		return 1;
	case OCALL:
		if(n->left != nil && n->left->type == ONAME && n->left->sym != nil) {
			char *s = n->left->sym->name;

			if(!strcmp(s, "exit") || !strcmp(s, "_exit") ||
			   !strcmp(s, "_Exit") || !strcmp(s, "abort") ||
			   !strcmp(s, "longjmp") || !strcmp(s, "quick_exit") ||
			   !strcmp(s, "fatal") || !strcmp(s, "panic") ||
			   !strcmp(s, "abort_") || !strcmp(s, "unreachable"))
				return 0;
		}
		return 1;
	case OASGN:
	case OADDEQ:
	case OSUBEQ:
	case OMULEQ:
	case ODIVEQ:
	case OMODEQ:
	case OANDEQ:
	case OOREQ:
	case OXOREQ:
	case OLSHEQ:
	case ORSHEQ:
	case OPINC:
	case OPDEC:
	case OEINC:
	case OEDEC:
	case OUNDECL:
		return 1;
	default:
		return 0;
	}
}

/*
 * `...` as a value (users_guide.md, "The `...` Formal Parameter"): in
 * the original it was the address on the stack just past the last
 * named parameter, the variable arguments following it in fixed-width
 * slots. On amd64 they arrive in registers, so there is nothing there
 * to point at. A variadic function that uses `...` as a value instead
 * copies its variable arguments into a local array on entry - with
 * va_start/va_arg, as many as Nvarg - and `...` is that array. The
 * slots have the type `...` is cast to (`((int*)...)[i]`, the guide's
 * avg(), gets int slots), or that of the pointer it is assigned to
 * uncast (`void **p = ...` gets void* slots), or are 8-byte words
 * otherwise.
 * Like the original, reading past the arguments actually passed
 * yields garbage, not an error - and for the same reason the copy has
 * a fixed size: a variadic function cannot know how many arguments it
 * was given (neither could the original, which read them straight off
 * the stack), so there is no count to size it by or to check against.
 */
enum { Nvarg = 64 };

static int
isvargmark(Node *n)
{
	return n != nil && n->type == OADDR && n->left != nil &&
		n->left->type == ONAME && n->left->sym != nil &&
		n->left->sym->name != nil && strcmp(n->left->sym->name, "...") == 0;
}

/*
 * Collect the `...` marks: into args[] those passed straight as a call
 * argument (argpos: under an OCALL's argument list), into marks[] the
 * others. elem: the pointee of the first cast applied to one, or of
 * the pointer one is assigned to.
 */
static void
findvarg(Node *n, Node *par, int argpos, Node **marks, int *nmark,
	Node **args, int *narg, Type **elem)
{
	/* an explicit stack, in the recursive order: a function body nests
	 * one OLIST per statement, too deep to recurse into */
	struct { Node *n, *par; int argpos; } *st, x;
	int nst, cap;

	cap = 64;
	st = malloc(cap * sizeof st[0]);
	if(st == nil)
		fatal("out of memory");
	nst = 0;
	st[nst].n = n;
	st[nst].par = par;
	st[nst++].argpos = argpos;
	while(nst > 0) {
		x = st[--nst];
		n = x.n;
		if(n == nil)
			continue;
		if(isvargmark(n)) {
			if(x.argpos) {
				if(*narg < 64)
					args[(*narg)++] = n;
				continue;
			}
			if(x.par != nil && x.par->type == OCONV && x.par->t != nil &&
			   x.par->t->type == TIND && x.par->t->next != nil &&
			   x.par->t->next->size > 0 && *elem == nil)
				*elem = x.par->t->next;
			/* uncast, `p = ...`: the slots have the type p points
			 * to, so they are read through the type they were
			 * stored with (C's aliasing rules) */
			if(x.par != nil && x.par->type == OASGN && x.par->right == n &&
			   x.par->left != nil && x.par->left->t != nil &&
			   x.par->left->t->type == TIND && x.par->left->t->next != nil &&
			   x.par->left->t->next->size > 0 && *elem == nil)
				*elem = x.par->left->t->next;
			if(*nmark < 64)
				marks[(*nmark)++] = n;
			continue;
		}
		if(nst + 2 > cap) {
			cap *= 2;
			st = realloc(st, cap * sizeof st[0]);
			if(st == nil)
				fatal("out of memory");
		}
		argpos = n->type == OCALL ? 1 : n->type == OLIST ? x.argpos : 0;
		/* right first on the stack: the left is visited first */
		st[nst].n = n->right;
		st[nst].par = n;
		st[nst++].argpos = argpos;
		st[nst].n = n->left;
		st[nst].par = n;
		st[nst++].argpos = n->type == OCALL ? 0 : argpos;
	}
	free(st);
}

static Node*
lastnamed(Node *n)
{
	Node *r;

	if(n == nil)
		return nil;
	if(n->type == OLIST) {
		r = lastnamed(n->right);
		return r != nil ? r : lastnamed(n->left);
	}
	if(n->type == ONAME && n->sym != nil)
		return n;
	return nil;
}

static void
vargvalue(Node *body, Node *name)
{
	Node *marks[64], *args[64], *last, *arr, *ap, *st, *e, *a;
	Type *elem, *vt, *ta;
	int nmark, narg, i;

	if(body == nil || body->type != OBLOCK)
		return;
	elem = nil;
	nmark = narg = 0;
	findvarg(body->left, body, 0, marks, &nmark, args, &narg, &elem);
	if(nmark == 0 && narg == 0)
		return;
	/* name->left is the function's own node, its ->left the parameters */
	last = name != nil && name->left != nil ? lastnamed(name->left->left) : nil;
	if(last == nil) {
		diag(name, "`...' used as a value needs a named parameter before it");
		return;
	}
	if(narg > 0) {
		/*
		 * `doprint(buf, e, fmt, ...)`: `...` handed straight to a call
		 * is the base of the variable argument list, which a callee
		 * reads as a va_list - so that is what it gets, started on
		 * entry. (No va_end: on the targets this runs on it only
		 * marks the list as done.)
		 */
		ap = stknode(builtinvalisttype());
		nextistid(nil);
		latetemps = latetemps == nil ? ap : an(OLIST, latetemps, ap);
		a = an(ONAME, nil, nil);
		a->sym = last->sym;
		derivetype(a);
		body->left = an(OLIST, an(OVASTART, dupn(ap), a), body->left);
		for(i = 0; i < narg; i++)
			*args[i] = *dupn(ap);
	}
	if(nmark == 0)
		return;
	if(elem == nil)
		elem = builtype[TLINT];
	/* what va_arg fetches: the default argument promotions */
	vt = elem;
	if(((1<<elem->type) & MINTEGRAL) != 0 && elem->size < builtype[TINT]->size)
		vt = builtype[TINT];
	else if(elem->type == TSFLOAT)
		vt = builtype[TFLOAT];

	ta = at(TARRAY, elem);
	ta->size = Nvarg * elem->size;
	arr = stknode(ta);
	/* builtinvalisttype() primes the lexer for a following
	 * `typedef __builtin_va_list va_list;` - not the case here */
	ap = stknode(builtinvalisttype());
	nextistid(nil);
	latetemps = latetemps == nil ? arr : an(OLIST, latetemps, arr);
	latetemps = an(OLIST, latetemps, ap);

	a = an(ONAME, nil, nil);
	a->sym = last->sym;
	derivetype(a);
	st = an(OVASTART, dupn(ap), a);
	for(i = 0; i < Nvarg; i++) {
		e = an(OVAARG, dupn(ap), nil);
		e->t = vt;
		e = an(OASGN, an(OIND, an(OADD, dupn(arr), con(i)), nil), e);
		st = an(OLIST, st, e);
	}
	st = an(OLIST, st, an(OVAEND, dupn(ap), nil));
	body->left = an(OLIST, st, body->left);

	/* `...` is a void* (the guide), whatever its slots hold */
	for(i = 0; i < nmark; i++) {
		e = an(OCONV, dupn(arr), nil);
		e->t = at(TIND, builtype[TVOID]);
		*marks[i] = *e;
	}
}

/*
 * Storage the frontend creates while analysing an expression (compound
 * literals, including those type.c folds complex constants into) is queued
 * here and laid down by the next emission point, which has the compilation
 * context.  Queue order is creation order.
 */
static Node *pendingdata;
static void gendata0(const CompilationContext*, Node*);
static void emitstrings(const CompilationContext*);
static void flushstrings(const CompilationContext*);

void
queuedata(Node *n)
{
	pendingdata = pendingdata == nil ? n : an(OLIST, pendingdata, n);
}

static void
flushdata(const CompilationContext *context)
{
	Node *n;

	n = pendingdata;
	pendingdata = nil;
	emitstrings(context);
	gendata0(context, n);
}

/*
 * The semantic end of a function definition: complete, type-check and
 * rewrite its body.  Independent of any emitter; returns the body that
 * funemit() hands on.
 */
static Node*
funend(Node *body, Node *name)
{
	/* A guarded function `f() !{ ... }`: backends expect an OBLOCK body */
	if(body != nil && body->type == OLBLOCK)
		body = an(OBLOCK, body, nil);
	detachlocals(body);
	latetemps = nil;
	vargvalue(body, name);
	iter(body, 1);
	fillcompgotos();	/* `goto *p` case lists (decl.c) */
	bodytyping = 1;
	typechk(body, 0);
	bodytyping = 0;
	rewrite(body);
	reattachlocals();

	/* Alef: a function with a non-void result must return a value;
	 * falling off the end is an error. C99 6.9.1p12 only makes using
	 * the missing value undefined, so C gets the GCC/Clang warning.
	 * C99's implicit `return 0` for main() is honoured. */
	if(nerr == 0 && curfunc != nil && curfunc->t != nil &&
	   curfunc->t->next != nil && curfunc->t->next->type != TVOID &&
	   !(cmode && name->sym != nil && !strcmp(name->sym->name, "main")) &&
	   mayfall(body)) {
		if(cmode)
			warn(name, "control reaches end of non-void function %s", name->sym->name);
		else
			diag(name, "function %s must return a value: %P", name->sym->name, curfunc);
	}

	if(opt('t')) {
		print("\nSTATEMENTS:\n");
		ptree(body->left, 0);
		print("\nLOCALS:\n");
		ptree(body->right, 0);
	}

	name->left->right = body;
	return body;
}

/*
 * Emission: lay down data the analysis queued, then lower target-dependent
 * constructs and hand the function to the selected emitter.
 */

/*
 * A function of this unit's own (static) is laid down only when something
 * refers to it: what was emitted calls it or takes its address (code or
 * data), an alias names it, or it is a constructor or destructor - the
 * header's `static inline` helpers a unit never calls (musl's libm.h,
 * pthread_impl.h) would otherwise fill every object. Such a function waits
 * here, lowered, until the end of the unit.
 */
typedef struct Deferred Deferred;
struct Deferred {
	char *name;
	IrModule *m;	/* the function and its `par` arms */
	int done;
	Deferred *next;
};
static Deferred *deferred, **deferredtail = &deferred;	/* in source order:
				 * constructors run in the order they are laid down */

typedef struct Ref Ref;
struct Ref {
	char *name;
	Ref *next;
};
enum { Nrefs = 1024 };
static Ref *refs[Nrefs];
static char **asmtexts;		/* emitted asm templates: may name a function */
static int nasmtexts;

static unsigned
refhash(const char *s)
{
	unsigned h;

	for(h = 0; *s; s++)
		h = h * 31 + (unsigned char)*s;
	return h % Nrefs;
}

static int
referenced(const char *name)
{
	Ref *r;
	int i;

	for(r = refs[refhash(name)]; r != nil; r = r->next)
		if(strcmp(r->name, name) == 0)
			return 1;
	for(i = 0; i < nasmtexts; i++)
		if(strstr(asmtexts[i], name) != nil)
			return 1;
	return 0;
}

static void
refer(const char *name)
{
	Ref *r;
	unsigned h;

	if(name == nil)
		return;
	h = refhash(name);
	for(r = refs[h]; r != nil; r = r->next)
		if(strcmp(r->name, name) == 0)
			return;
	r = malloc(sizeof *r);
	r->name = malloc(strlen(name) + 1);
	strcpy(r->name, name);
	r->next = refs[h];
	refs[h] = r;
}

/* the names emitted data points at */
static void
refglobal(const IrGlobal *g)
{
	int k;

	for(k = 0; k < g->nrelocs; k++)
		refer(g->relocs[k].target);
}

/* the names emitted code calls or takes the address of */
static void
refmodule(const IrModule *m)
{
	const IrFunction *f;
	const IrBlock *b;
	const IrInst *i;

	for(f = m->funcs; f != nil; f = f->next)
		for(b = f->blocks; b != nil; b = b->next)
			for(i = b->first; i != nil; i = i->next) {
				if(i->callee != nil)
					refer(i->callee->name);
				if(i->global != nil)
					refer(i->global->name);
				if(i->op == IR_ASM && i->asmx != nil && i->asmx->tmpl != nil) {
					asmtexts = realloc(asmtexts, (nasmtexts + 1) * sizeof *asmtexts);
					asmtexts[nasmtexts++] = strdup(i->asmx->tmpl);
				}
			}
}

static void
irglobalout(const CompilationContext *context, IrGlobal *g)
{
	refglobal(g);
	context->backend->irglobal(context, g);
}

/* the body of one of this unit's own functions, when it is known */
static const IrFunction*
unitbody(const char *name)
{
	Deferred *d;

	for(d = deferred; d != nil; d = d->next)
		if(strcmp(d->name, name) == 0)
			return ir_function_find(d->m, name);
	return nil;
}

static void
irfuncsout(const CompilationContext *context, IrModule *m)
{
	IrFunction *f;
	char err[256];

	if(context->backend->inlines) {
		for(f = m->funcs; f != nil; f = f->next)
			ir_inline(f, unitbody);
		if(ir_verify(m, err, sizeof err) != 0)
			fatal("inlining into %s fails verification: %s", m->funcs->name, err);
	}
	refmodule(m);
	for(f = m->funcs; f != nil; f = f->next)
		if(f->blocks != nil)
			context->backend->irfunc(context, f);
}

/* the waiting functions something reached, until nothing more is */
static void
flushdeferred(const CompilationContext *context, const IrModule *unit)
{
	const IrAlias *a;
	const IrSymbolAttr *at;
	Deferred *d, *next;
	int changed;

	for(a = unit->aliases; a != nil; a = a->next)
		refer(a->target);
	for(at = unit->attrs; at != nil; at = at->next)
		if(at->constructor || at->destructor)
			refer(at->name);
	do {
		changed = 0;
		for(d = deferred; d != nil; d = d->next)
			if(!d->done && referenced(d->name)) {
				irfuncsout(context, d->m);
				d->done = 1;
				changed = 1;
			}
	} while(changed);
	for(d = deferred; d != nil; d = next) {
		next = d->next;
		ir_module_free(d->m);
		free(d->name);
		free(d);
	}
	deferred = nil;
	deferredtail = &deferred;
	flushstrings(context);
}

/*
 * The string literals made so far, for a native backend: kept until the
 * end of the unit, then emitted only if something refers to them (a
 * literal that only initialized an array, `char a[] = "..."`, is not).
 */
static IrModule **strmods;
static int nstrmods;

static void
emitstrings(const CompilationContext *context)
{
	IrModule *m;

	if(context->backend == nil)
		return;
	m = lower_strings(context);
	if(m == nil)
		return;
	strmods = realloc(strmods, (nstrmods + 1) * sizeof *strmods);
	if(strmods == nil)
		fatal("out of memory");
	strmods[nstrmods++] = m;
}

/* the string literals something refers to */
static void
flushstrings(const CompilationContext *context)
{
	IrGlobal *g;
	int k;

	for(k = 0; k < nstrmods; k++) {
		for(g = strmods[k]->globals; g != nil; g = g->next)
			if(referenced(g->name))
				irglobalout(context, g);
		ir_module_free(strmods[k]);
	}
	free(strmods);
	strmods = nil;
	nstrmods = 0;
}

/*
 * Block-scope `static` objects (OBLOCK.right holds declarations): laid
 * down before the function that declares them.
 */
static void
localstatics(const CompilationContext *context, Node *n)
{
	if(n == nil)
		return;
	if(n->type == OLIST) {
		localstatics(context, n->left);
		localstatics(context, n->right);
		return;
	}
	if(n->type == ONAME && (n->ti != nil ? n->ti->class : n->t != nil ? n->t->class : 0) == Internal) {
		IrModule *m;

		n->init = i128fixinit(n->init, n->t);
		m = lower_global_data(context, n);
		if(m != nil) {
			irglobalout(context, m->globals);
			ir_module_free(m);
		}
	}
}

static void
emitlocalstatics(const CompilationContext *context, Node *n)
{
	if(n == nil)
		return;
	if(n->type == OBLOCK || n->type == OLBLOCK) {
		localstatics(context, n->right);
		emitlocalstatics(context, n->left);
		return;
	}
	emitlocalstatics(context, n->left);
	emitlocalstatics(context, n->right);
}

/* Whether the backend takes every function the lowering defined. */
static int
irsupported(const CompilationContext *context, IrModule *m)
{
	IrFunction *f;

	if(context->backend->irsupports == nil)
		return 1;
	for(f = m->funcs; f != nil; f = f->next)
		if(f->blocks != nil && !context->backend->irsupports(context, f))
			return 0;
	return 1;
}

/*
 * A native backend generates every function from the IR: what does not
 * lower, or what the backend cannot select, is an error.  The C99 emitter
 * takes the AST (-d R still dumps the IR).
 */
static void
funemit(const CompilationContext *context, Node *name, Node *body)
{
	IrModule *m;
	IrFunction *f;
	ParArm *arm;

	flushdata(context);
	if(opt('q') != 0 || nerr != 0)
		return;
	if(context->backend == nil) {
		if(opt('R'))
			ir_module_free(lower_function(context, name, body, 1));
		cemit_func(name, body);
		return;
	}
	/* Alef concurrency becomes libalef calls only where the target has
	 * that runtime. */
	if(context->target->caps.concurrency_runtime)
		lowerconc(body);
	else if(refuseconc(context->target->name, body))
		return;
	m = lower_function(context, name, body, opt('R'));
	if(m == nil)
		diag(name, "%s cannot be compiled through the IR: %s",
			name->sym->name, lower_why());
	else if(!irsupported(context, m))
		diag(name, "%s: the %s backend cannot select its IR",
			name->sym->name, context->target->arch->name);
	else {
		IrGlobal *g;

		/* what the function refers to first: strings, block statics,
		 * data the lowering itself defined (-fsanitize records) */
		emitstrings(context);
		for(g = m->globals; g != nil; g = g->next)
			if(g->defined)
				irglobalout(context, g);
		emitlocalstatics(context, body);
		for(arm = pendingpararms; arm != nil; arm = arm->next)
			emitlocalstatics(context, arm->body);
		/* the guarded blocks' locks: zeroed statics of this unit */
		localstatics(context, guardsites);
		/* the function, then its `par` arms and thunks: now, or - this
		 * unit's own - once something refers to it */
		f = ir_function_find(m, name->sym->name);
		if(f != nil && f->linkage == IR_LOCAL) {
			Deferred *d;

			d = malloc(sizeof *d);
			d->name = strdup(f->name);
			d->m = m;
			d->done = 0;
			d->next = nil;
			*deferredtail = d;
			deferredtail = &d->next;
			m = nil;
		} else
			irfuncsout(context, m);
	}
	pendingpararms = nil;
	guardsites = nil;
	if(m != nil)
		ir_module_free(m);
}

void
fungen(const CompilationContext *context, Node *body, Node *name)
{
	long oline, opline;
	int opcol;

	/* the lexer's position: checking the body points `line` at nodes */
	oline = line;
	opline = srcposline;
	opcol = srcposcol;
	body = funend(body, name);
	funemit(context, name, body);
	leaveblock();
	line = oline;
	srcposline = opline;
	srcposcol = opcol;
}

/*
 * gendata(): each native architecture's own code.c defined an
 * identical copy - lays down a global/static declaration's data
 * (parl.y's decllist rule calls it once per top-level declaration).
 */
void
gendata(const CompilationContext *context, Node *n)
{
	flushdata(context);
	gendata0(context, n);
}

static void
gendata0(const CompilationContext *context, Node *n)
{
	if(n == nil)
		return;

	switch(n->type) {
	default:
		gendata0(context, n->left);
		gendata0(context, n->right);
		break;

	case OAGDECL:
	case OUNDECL:
	case OADTDECL:
	case OSETDECL:
	case OFUNC:
		/* Type-only declarations and functions (fungen() already
		 * emitted the latter) have no data of their own to lay
		 * down - matches every native backend's own gendata(). */
		break;

	case ONAME:
		/*
		 * `static double complex g = 3.0 + 2.0*I;`: type.c folds the
		 * initializer to a constant compound-literal static; take its
		 * `{re, im}` list as g's own initializer.
		 */
		if(n->init != nil && n->t != nil && iscomplex(n->t)) {
			Node *c = n->init;

			while(c->type == OTCHKED || c->type == OCONV)
				c = c->left;
			if(c->type == ONAME && c->ti != nil && c->ti->init != nil &&
			   c->ti->init->type == OILIST)
				n->init = c->ti->init;
		}
		/*
		 * A bare function prototype (`extern RetType f(args);` -
		 * real C's everyday forward declaration, needed to call a
		 * function before its own later definition in the same
		 * file: lmem.c calling luaM_saferealloc_(), declared this
		 * way in lmem.h) is class External, not Internal/Global -
		 * silently skipped here before, so the real gcc/clang
		 * compiling the *generated* C never saw it and correctly
		 * flagged an implicit declaration of its own. cemit_global()
		 * already has real, working TFUNC-prototype emission (used
		 * today for every Internal/Global function prototype) -
		 * this was the only thing keeping it from also firing for
		 * an External one. Plain External *variables* with no
		 * initializer of their own (their real storage defined in a
		 * different translation unit) still aren't emitted here:
		 * unlike a function prototype, cemit_global() has no `extern`
		 * C keyword of its own to spell that with, and emitting a
		 * second, non-extern definition would be real, if latent,
		 * wrong C.
		 *
		 * An External variable WITH a real initializer (`extern int
		 * x = 5;`) is a different shape entirely - real C's own
		 * `extern` is completely redundant on an actual definition,
		 * identical to no storage class at all. Real, unmodified Lua
		 * 5.4's own `LUA_API` macro (luaconf.h) expands to plain
		 * `extern` on Linux, so every `lua_*`/`luaL_*` GLOBAL this way
		 * reads exactly like this. This node genuinely has real bytes
		 * to lay down (an initializer only ever exists on a real
		 * definition, never a bare declaration) - skipping it here,
		 * the same way a truly storage-less `extern int x;` correctly
		 * is, silently dropped it: alef-ld (the current implementation's "Falta fazer" #1,
		 * this session's own new tool) never saw the symbol at all,
		 * "símbolo indefinido" at every real reference to it in every
		 * OTHER file, confirmed via an `extern int meaning = 42;`
		 * repro once real cross-file linking made a missing DATA
		 * symbol observable (native.c's own separate isexported()
		 * fix covers the analogous missing-FUNCTION-symbol case).
		 */
		n->init = i128fixinit(n->init, n->t);	/* __int128: { lo, hi } */
		if(n->t->class == Internal || n->t->class == Global || n->t->type == TFUNC ||
		   (n->t->class == External && n->init != nil)) {
			if(context->backend != nil) {
				IrModule *m = lower_global_data(context, n);
				if(m != nil) {
					irglobalout(context, m->globals);
					ir_module_free(m);
				}
			} else
				cemit_global(n);
		}
		/*
		 * `extern T x;` of a variable defined in another unit (regexec.l's
		 * `_relist`, defined in regaux.l): the generated C needs the
		 * declaration too. The native backend resolves it at link time.
		 */
		else if(context->backend == nil && n->t->class == External && n->init == nil)
			cemit_extern(n);
		break;
	}
}

/*
 * strop(): each native architecture's own inst.c defined an
 * identical copy - sets up whatever per-compilation-unit runtime
 * table the backend needs before any function bodies are generated
 * (parl.y's prog rule calls it once, after packdepend()).
 */
void
strop(void)
{
	/* See cemit_init()'s own note on why it's idempotent and safe -
	 * cheap - to call again here even though gendata()/fungen() have
	 * already called it for every real compilation unit. */
	cemit_init();
}

/*
 * dupok(): each native architecture's own output.c defined an
 * identical copy - marks the most recently declared symbol as
 * allowed to be a duplicate across compilation units (decl.c's
 * fundecl() calls it right after declaring the generated pack/
 * unpack/poly-assignment helper functions pack.c/init.c synthesize,
 * which are expected to be emitted once per signature but may be
 * requested from more than one compilation unit).
 */
void
dupok(void)
{
	/*
	 * Not applicable, not a gap: this marks a symbol as safe to
	 * define identically in more than one *separately compiled*
	 * translation unit, so the linker doesn't reject the duplicate
	 * (pack.c/init.c's synthesized pack/unpack/poly-assignment
	 * helpers are requested per-signature, so two .l files using the
	 * same channel element type would otherwise both emit one). This
	 * port only ever generates one C99 file per alefc invocation
	 * (main.c's compile()) with no notion yet of linking several
	 * together - see alefrt.h's port note on the channel "signature"
	 * argument for the same underlying gap - so there is no second
	 * definition for the linker to see in the first place.
	 */
}

/*
 * objfile()/sfile(): each native architecture's own output.c defined
 * identical copies - write the whole compilation unit's accumulated
 * Inst stream out as a Plan 9 object file (objfile()) or as
 * assembly text (sfile(), the `-S` flag) to the given path. main.c's
 * compile() (not yet ported) calls exactly one of the two, once, at
 * the very end of compiling a file.
 */
void
objfile(const CompilationContext *context, char *path)
{
	IrModule *unit;

	flushdata(context);
	if(context->backend == nil) {
		lower_finish();
		cemit_finish(path);
		return;
	}
	if(context->backend->finish == nil)
		fatal("%s backend writes assembly text: use -S and alef-as",
			context->target->arch->name);
	unit = lower_unit(context);
	flushdeferred(context, unit);
	lower_finish();
	context->backend->finish(context, unit, path);
	ir_module_free(unit);
}

void
sfile(const CompilationContext *context, char *path)
{
	/*
	 * the table-driven toolchain's implementation: the native backend now
	 * has a real "assembly text" form - six_print() walks the exact
	 * same Inst chain six_finish()/six_encode() would, printing
	 * alef-as's own .s syntax instead of encoding bytes directly.
	 * `-6 -S` writes that; alef-as (the table-format contract) + alef-ld
	 * then take over where six_encode() otherwise would have. The
	 * C99 backend is unchanged: its own .c source already IS the
	 * human-readable form, so `-S` there still writes exactly what
	 * objfile() would.
	 */
	flushdata(context);
	if(context->backend != nil) {
		IrModule *unit;

		unit = lower_unit(context);
		flushdeferred(context, unit);
		lower_finish();
		context->backend->print(context, unit, path);
		ir_module_free(unit);
	} else
		objfile(context, path);
}

/*
 * outinit(): each native architecture's own output.c defined an
 * identical copy, called once from main() (not yet ported when this
 * file's other stubs were first written - see main.c's own port
 * notes) right alongside kinit()/typeinit(). Despite living in
 * "output.c", it's real frontend work, not code generation: it
 * synthesizes the Node pointer / Type pairs (procnode, allocnode, sendnode,
 * ...) that type.c/type2.c/type3.c's dupn(allocnode) &c. calls
 * already assume are non-nil - each one a symbol reference to a
 * runtime library entry point (ALEF_proc, malloc, ALEFcheck, ...)
 * with a synthesized function-pointer type, standing in for the
 * language primitives (proc/task/alloc/unalloc/chan send-receive/
 * check/...) that have no literal spelling to look up in the symbol
 * table otherwise. Ported for real, since without it every one of
 * those primitives crashes the type checker on a nil dupn() - not a
 * hypothetical: see the crash samples/03_pointers.l's `alloc p;`
 * produced (dupn(allocnode) with allocnode still nil) before this was
 * added.
 *
 * Dropped: the `fmtinstall()` calls for 'i'/'a'/'q'/'B'/'R' (iconv/
 * aconv/qconv/Bconv/Rconv - print verbs for the Inst stream's own
 * instructions/addresses/data/bit-sets/registers, meaningless without
 * one) and `sucalc(n)` on each synthesized node (register-allocator
 * addressability analysis - the same reasoning misc.c's stknode()
 * port note gives for dropping its own offset/sucalc half: nothing
 * this port's frontend reads - only chklval()'s `n->islval` check
 * does, and that's never applied to these call-target nodes) and the
 * `zprog` Prog-template initialization at the end (Inst-stream
 * bookkeeping with no analogue here - see parl.h's port note on
 * dropping Inst/Jmps entirely).
 */
void
outinit(void)
{
	static struct {
		char	*name;
		Node	**p;
	} rt[] = {
		{ "ALEF_proc",		&procnode },
		{ "ALEF_task",		&tasknode },
		{ "ALEF_send",		&sendnode },
		{ "ALEF_exit",		&exitnode },
		{ "ALEF_selrecv",	&selrecv },
		{ "ALEF_selsend",	&selsend },
		{ "ALEF_doselect",	&doselect },
		{ "ALEF_varselect",	&varselect },
		{ "ALEF_pfork",		&pforknode },
		{ "ALEF_pexit",		&pexitnode },
		{ "ALEF_pdone",		&pdonenode },
		{ "ALEF_par",		&parnode },
		{ "ALEF_lock",		&locknode },
		{ "ALEF_unlock",		&unlocknode },
		{ "ALEF_guardenter",	&guardenternode },
		{ "ALEF_guardleave",	&guardleavenode },
		{ "ALEF_csnd",		&csndnode },
		{ "ALEF_crcv",		&crcvnode },
		{ "ALEF_chana",		&challocnode },
		{ "ALEF_chanva",	&chvallocnode },
		{ "ALEF_chanu",		&chunallocnode },
		{ "malloc",		&allocnode },
		{ "free",		&unallocnode },
		{ "ALEF_gin",		&ginode },
		{ "ALEF_gou",		&gonode },
		{ "memmove",		&movenode },
		{ "ALEFcheck",		&checknode },
		{ "terminate",		&terminatenode },
		{ "exit",		&libcexitnode },
	};
	Node *n;
	Type *t;
	unsigned i;

	for(i = 0; i < sizeof(rt)/sizeof(rt[0]); i++) {
		n = an(ONAME, nil, nil);
		n->sym = enter(rt[i].name, Tid);

		t = builtype[TVOID];
		if(rt[i].p == &allocnode)
			t = at(TIND, t);
		t = at(TFUNC, t);
		t->proto = an(ONAME, an(OVARARG, nil, nil), nil);
		t->proto->sym = n->sym;
		if(rt[i].p == &checknode)
			t = at(TIND, t);

		n->t = t;
		n->ti = ati(t, Global);
		*(rt[i].p) = n;
	}
}

/*
 * typerec(): defined in the original port/acid.c, not one of the
 * native backends - Acid debugger declaration output (writes to the
 * Biobuf `ao` in Acid's own syntax). Acid support isn't a goal of
 * this port (see the note on pbt() in decl.c for the same reasoning)
 * and every call site is already guarded by `if(acid)`-shaped checks
 * that are never true in this port (acid is never turned on), so
 * this stub is never actually reached - kept only so type3.c, which
 * calls it, doesn't need its own dead code path removed by hand.
 */
void
typerec(Node *n, Type *t)
{
	USED(n); USED(t);
}

/*
 * `__asm__("...");` at file scope: the native backend lays its text down
 * among the unit's functions, in order.
 */
void
gentoplevelasm(const CompilationContext *context, String *s)
{
	char *text;

	if(context->backend == nil || context->backend->toplevelasm == nil) {
		diag(nil, "file-scope asm is not supported by the %s backend",
			context->backend == nil ? "C99" : context->target->arch->name);
		return;
	}
	flushdata(context);
	text = malloc(s->len + 1);
	if(text == nil)
		fatal("out of memory");
	memmove(text, s->string, s->len);
	text[s->len] = 0;
	context->backend->toplevelasm(context, text);
	free(text);
}
