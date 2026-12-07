/*
 * target.h's own implementation - the only translation unit that ever
 * includes isa/build/architectures.h (the generated tab_architectures[]
 * table). Standalone C, no project-specific dependency (no globl.h/
 * parl.h, no native.c fatal() convention) - same reasoning objfmt/obj6.c's
 * own header already gives for why its sibling infrastructure files
 * stay dependency-free: this file has real callers on both sides of
 * that boundary (native.c, a front-end-heavy file; alef-as/alef-ld,
 * which are not) and has no reason to pull either's own conventions
 * in just to pick one.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "isa_target.h"
#include "architectures.h"

const IsaTarget *
target_load(const char *march)
{
	static IsaTarget loaded[TAB_NARCHITECTURES];
	static int nloaded;
	int i;

	for(i = 0; i < nloaded; i++)
		if(!strcmp(loaded[i].name, march))
			return &loaded[i];

	for(i = 0; i < TAB_NARCHITECTURES; i++) {
		const TabArchitecture *a = &tab_architectures[i];
		if(strcmp(a->name, march))
			continue;
		loaded[nloaded].name = a->name;
		loaded[nloaded].info = a->info;
		loaded[nloaded].regs = a->regs;
		loaded[nloaded].nregs = a->nregs;
		loaded[nloaded].abilists = a->abilists;
		loaded[nloaded].nabilists = a->nabilists;
		loaded[nloaded].arch = a;
		return &loaded[nloaded++];
	}
	return NULL;
}

static const TabAbiList *
findabi(const IsaTarget *t, const char *name)
{
	int i;

	for(i = 0; i < t->nabilists; i++)
		if(!strcmp(t->abilists[i].name, name))
			return &t->abilists[i];
	fprintf(stderr, "target: architecture '%s' has no .ABI '%s'\n", t->name, name);
	exit(1);
}

int
target_abi_reg(const IsaTarget *t, const char *name, int idx)
{
	const TabAbiList *a = findabi(t, name);

	if(idx < 0 || idx >= a->nregs) {
		fprintf(stderr, "target: .ABI '%s' (arch '%s') has %d register%s, index %d out of range\n",
			name, t->name, a->nregs, a->nregs == 1 ? "" : "s", idx);
		exit(1);
	}
	return a->regs[idx];
}

int
target_abi_nreg(const IsaTarget *t, const char *name)
{
	return findabi(t, name)->nregs;
}

const TabCpu *
target_cpu(const IsaTarget *t, const char *name)
{
	int i;

	for(i = 0; i < t->arch->ncpus; i++)
		if(name ? !strcmp(t->arch->cpus[i].name, name) : t->arch->cpus[i].isdefault)
			return &t->arch->cpus[i];
	return NULL;
}

const char *
target_cpu_names(const IsaTarget *t)
{
	static char names[256];
	int i;

	names[0] = 0;
	for(i = 0; i < t->arch->ncpus; i++) {
		if(strlen(names) + strlen(t->arch->cpus[i].name) + 2 > sizeof names)
			break;
		if(i)
			strcat(names, " ");
		strcat(names, t->arch->cpus[i].name);
	}
	return names;
}

static int
nameeq(const char *a, const char *b)
{
	for(; *a != 0 && *b != 0; a++, b++)
		if(tolower((unsigned char)*a) != tolower((unsigned char)*b))
			return 0;
	return *a == *b;
}

static const char*
asmprefix(const IsaTarget *t, const char *name)
{
	int i;

	if(t == NULL || name == NULL || strncmp(name, ".alefsym.", 9) == 0)
		return NULL;
	for(i = 0; i < t->nregs; i++)
		if(nameeq(name, t->regs[i].name))
			return ".alefsym.";
	return "";
}

size_t
target_asm_name_size(const IsaTarget *t, const char *name)
{
	const char *prefix;

	prefix = asmprefix(t, name);
	if(prefix == NULL)
		return 0;
	return strlen(prefix) + strlen(name) + 1;
}

int
target_asm_name(const IsaTarget *t, const char *name, char *out, size_t n)
{
	const char *prefix;
	int written;

	prefix = asmprefix(t, name);
	if(prefix == NULL || out == NULL || n == 0)
		return -1;
	written = snprintf(out, n, "%s%s", prefix, name);
	return written < 0 || (size_t)written >= n ? -1 : 0;
}

typedef struct CachedAsmName CachedAsmName;
struct CachedAsmName {
	const IsaTarget *target;
	char *source;
	char *assembly;
	CachedAsmName *next;
};

static CachedAsmName *asmnames;

char *
target_asm_name_cached(const IsaTarget *t, const char *name)
{
	CachedAsmName *p;
	size_t n;

	if(t == NULL || name == NULL)
		return NULL;
	for(p = asmnames; p != NULL; p = p->next)
		if(p->target == t && strcmp(p->source, name) == 0)
			return p->assembly;
	n = target_asm_name_size(t, name);
	if(n == 0)
		return NULL;
	p = malloc(sizeof *p);
	if(p == NULL)
		return NULL;
	p->source = malloc(strlen(name) + 1);
	p->assembly = malloc(n);
	if(p->source == NULL || p->assembly == NULL) {
		free(p->source);
		free(p->assembly);
		free(p);
		return NULL;
	}
	strcpy(p->source, name);
	if(target_asm_name(t, name, p->assembly, n) < 0) {
		free(p->source);
		free(p->assembly);
		free(p);
		return NULL;
	}
	p->target = t;
	p->next = asmnames;
	asmnames = p;
	return p->assembly;
}

void
target_asm_name_cache_clear(const IsaTarget *t)
{
	CachedAsmName **link, *p;

	link = &asmnames;
	while((p = *link) != NULL) {
		if(t != NULL && p->target != t) {
			link = &p->next;
			continue;
		}
		*link = p->next;
		free(p->source);
		free(p->assembly);
		free(p);
	}
}
