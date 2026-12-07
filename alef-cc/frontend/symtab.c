/*
 * Scoped, namespace-aware symbol table for C mode. See symtab.h.
 */
#include <stdlib.h>
#include <string.h>

#include "symtab.h"

static char*
dupstr(char *s)
{
	char *p;
	size_t n;

	n = strlen(s) + 1;
	p = malloc(n);
	if(p)
		memcpy(p, s, n);
	return p;
}

static unsigned
hashname(char *name)
{
	unsigned h;
	char *p;

	h = 0;
	for(p = name; *p; p++)
		h = h*3 + (unsigned)*p;
	return h % SymtabHashsize;
}

static Symbind*
findbucket(Symbind *b, char *name, int ns)
{
	for(; b; b = b->hash)
		if(b->ns == ns && strcmp(b->name, name) == 0)
			return b;
	return 0;
}

static void
unlinkbucket(Symtab *t, unsigned h, Symbind *b)
{
	Symbind *p, **pp;

	pp = &t->hash[h];
	for(p = *pp; p; p = p->hash){
		if(p == b){
			*pp = b->hash;
			return;
		}
		pp = &p->hash;
	}
}

Symtab*
symtab_new(void)
{
	Symtab *t;

	t = malloc(sizeof(*t));
	if(t == 0)
		return 0;
	memset(t, 0, sizeof(*t));
	return t;
}

void
symtab_free(Symtab *t)
{
	Symbind *b, *n;

	if(t == 0)
		return;
	while(t->depth > 0)
		symtab_leave_scope(t);
	for(b = t->scopes[0]; b; b = n){
		n = b->scopenext;
		free(b->name);
		free(b);
	}
	free(t);
}

void
symtab_enter_scope(Symtab *t)
{
	if(t->depth + 1 >= SymtabMaxScope)
		return;
	t->depth++;
	t->scopes[t->depth] = 0;
}

void
symtab_leave_scope(Symtab *t)
{
	Symbind *b, *n;
	unsigned h;

	if(t->depth <= 0)
		return;

	for(b = t->scopes[t->depth]; b; b = n){
		n = b->scopenext;
		h = hashname(b->name);
		unlinkbucket(t, h, b);
		if(b->shadow){
			b->shadow->hash = t->hash[h];
			t->hash[h] = b->shadow;
		}
		free(b->name);
		free(b);
	}
	t->scopes[t->depth] = 0;
	t->depth--;
}

int
symtab_depth(Symtab *t)
{
	return t->depth;
}

Symbind*
symtab_lookup(Symtab *t, char *name, int ns)
{
	return findbucket(t->hash[hashname(name)], name, ns);
}

Symbind*
symtab_lookup_here(Symtab *t, char *name, int ns)
{
	Symbind *b;

	b = symtab_lookup(t, name, ns);
	if(b == 0 || b->scope != t->depth)
		return 0;
	return b;
}

Symbind*
symtab_insert(Symtab *t, char *name, int ns, int kind, void *decl)
{
	Symbind *b, *cur;
	unsigned h;

	if(ns < 0 || ns >= NsCount || name == 0)
		return 0;

	h = hashname(name);
	cur = findbucket(t->hash[h], name, ns);
	if(cur && cur->scope == t->depth){
		cur->kind = kind;
		cur->decl = decl;
		return cur;
	}

	b = malloc(sizeof(*b));
	if(b == 0)
		return 0;
	memset(b, 0, sizeof(*b));
	b->name = dupstr(name);
	if(b->name == 0){
		free(b);
		return 0;
	}
	b->ns = ns;
	b->kind = kind;
	b->scope = t->depth;
	b->decl = decl;
	b->shadow = cur;
	b->scopenext = t->scopes[t->depth];
	t->scopes[t->depth] = b;

	if(cur)
		unlinkbucket(t, h, cur);
	b->hash = t->hash[h];
	t->hash[h] = b;
	return b;
}
