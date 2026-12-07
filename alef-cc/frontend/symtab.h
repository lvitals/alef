/*
 * Scoped, namespace-aware symbol table for C mode.
 *
 * A binding is (spelling, namespace, scope, kind, declaration). Used by
 * C-mode lookup; Alef keeps enter()/lookup() and its heuristics.
 */
#ifndef ALEF_SYMTAB_H
#define ALEF_SYMTAB_H

enum
{
	NsOrdinary	= 0,	/* variables, functions, typedefs, enumerators */
	NsTag,			/* struct / union / enum tags */
	NsLabel,		/* goto labels */
	NsMember,		/* struct / union members (per-type; reserved) */
	NsCount
};

enum
{
	BkObject	= 0,	/* variable, function, parameter, enumerator */
	BkTypedef,
	BkTag,
	BkLabel,
	BkMember
};

enum
{
	SymtabMaxScope	= 64,
	SymtabHashsize	= 128
};

typedef struct Symbind	Symbind;
typedef struct Symtab	Symtab;

struct Symbind
{
	char*		name;		/* spelling */
	int		ns;		/* namespace (Ns*) */
	int		kind;		/* Bk* */
	int		scope;		/* scope depth at insert */
	void*		decl;		/* Tinfo* / Type* / Sym* depending on kind */
	Symbind*	shadow;		/* outer binding of the same (name, ns) */
	Symbind*	hash;		/* next in hash bucket */
	Symbind*	scopenext;	/* next binding inserted at this scope */
};

struct Symtab
{
	Symbind*	hash[SymtabHashsize];
	Symbind*	scopes[SymtabMaxScope];
	int		depth;		/* 0 = file scope */
};

Symtab*		symtab_new(void);
void		symtab_free(Symtab*);

void		symtab_enter_scope(Symtab*);
void		symtab_leave_scope(Symtab*);
int		symtab_depth(Symtab*);

/*
 * Insert at the current scope. If (name, ns) already exists at this
 * scope, rebinds kind/decl in place and returns that binding (caller
 * diagnoses illegal redeclarations). Otherwise creates a new binding
 * that shadows any outer one; decl may be nil.
 */
Symbind*	symtab_insert(Symtab*, char *name, int ns, int kind, void *decl);

/* Innermost binding of (name, ns), or nil. */
Symbind*	symtab_lookup(Symtab*, char *name, int ns);

/* Binding of (name, ns) at the current scope only, or nil. */
Symbind*	symtab_lookup_here(Symtab*, char *name, int ns);

#endif
