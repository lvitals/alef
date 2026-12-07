/*
 * Isolated unit tests for alef-cc/symtab.c.
 * Insert, lookup, shadowing, and scope exit — no lexer, no parser.
 */
#include <stdio.h>
#include <string.h>

#include "symtab.h"

static int failures;
static int checks;

static void
expect(int cond, const char *what)
{
	checks++;
	if(!cond){
		fprintf(stderr, "FAIL: %s\n", what);
		failures++;
	}
}

static void
test_insert_lookup(void)
{
	Symtab *t;
	Symbind *a, *b;
	int da, db;

	da = 1;
	db = 2;
	t = symtab_new();
	expect(t != 0, "symtab_new");
	expect(symtab_depth(t) == 0, "file scope depth 0");

	a = symtab_insert(t, "x", NsOrdinary, BkObject, &da);
	expect(a != 0 && a->decl == &da && a->scope == 0 && a->kind == BkObject,
		"insert ordinary x");
	expect(symtab_lookup(t, "x", NsOrdinary) == a, "lookup ordinary x");
	expect(symtab_lookup(t, "x", NsTag) == 0, "ordinary x is not a tag");

	b = symtab_insert(t, "x", NsTag, BkTag, &db);
	expect(b != 0 && b != a && b->decl == &db, "same spelling, different ns");
	expect(symtab_lookup(t, "x", NsTag) == b, "lookup tag x");
	expect(symtab_lookup(t, "x", NsOrdinary) == a, "ordinary x unchanged");

	expect(symtab_insert(t, "x", NsOrdinary, BkTypedef, &db) == a,
		"same-scope rebind returns existing");
	expect(a->kind == BkTypedef && a->decl == &db, "same-scope rebind updates");

	symtab_free(t);
}

static void
test_shadowing(void)
{
	Symtab *t;
	Symbind *outer, *inner;
	int o, i;

	o = 10;
	i = 20;
	t = symtab_new();
	outer = symtab_insert(t, "n", NsOrdinary, BkTypedef, &o);
	expect(outer != 0 && outer->kind == BkTypedef, "outer typedef");

	symtab_enter_scope(t);
	expect(symtab_depth(t) == 1, "enter scope → depth 1");
	expect(symtab_lookup(t, "n", NsOrdinary) == outer, "outer visible before shadow");

	inner = symtab_insert(t, "n", NsOrdinary, BkObject, &i);
	expect(inner != 0 && inner != outer && inner->kind == BkObject, "inner shadows");
	expect(inner->shadow == outer, "shadow link points outward");
	expect(symtab_lookup(t, "n", NsOrdinary) == inner, "lookup finds inner");
	expect(symtab_lookup_here(t, "n", NsOrdinary) == inner, "lookup_here finds inner");

	symtab_leave_scope(t);
	expect(symtab_depth(t) == 0, "leave scope → depth 0");
	expect(symtab_lookup(t, "n", NsOrdinary) == outer, "outer restored after leave");
	expect(outer->kind == BkTypedef, "outer kind restored");

	symtab_free(t);
}

static void
test_nested_scopes(void)
{
	Symtab *t;
	Symbind *a, *b, *c;
	int va, vb, vc;

	va = 1;
	vb = 2;
	vc = 3;
	t = symtab_new();
	a = symtab_insert(t, "a", NsOrdinary, BkObject, &va);

	symtab_enter_scope(t);
	b = symtab_insert(t, "b", NsOrdinary, BkObject, &vb);
	expect(symtab_lookup(t, "a", NsOrdinary) == a, "outer a visible in inner");
	expect(symtab_lookup(t, "b", NsOrdinary) == b, "inner b visible");

	symtab_enter_scope(t);
	c = symtab_insert(t, "a", NsOrdinary, BkObject, &vc);
	expect(symtab_lookup(t, "a", NsOrdinary) == c, "innermost a");
	expect(symtab_lookup(t, "b", NsOrdinary) == b, "middle b still visible");
	expect(c->shadow == a, "innermost shadows file-scope a");

	symtab_leave_scope(t);
	expect(symtab_lookup(t, "a", NsOrdinary) == a, "a restored to file-scope");
	expect(symtab_lookup(t, "b", NsOrdinary) == b, "b still in middle scope");

	symtab_leave_scope(t);
	expect(symtab_lookup(t, "b", NsOrdinary) == 0, "b gone after middle leave");
	expect(symtab_lookup(t, "a", NsOrdinary) == a, "a still at file scope");

	symtab_free(t);
}

static void
test_labels_and_members(void)
{
	Symtab *t;
	Symbind *lab, *mem, *ord;
	int x;

	x = 0;
	t = symtab_new();
	ord = symtab_insert(t, "foo", NsOrdinary, BkObject, &x);
	lab = symtab_insert(t, "foo", NsLabel, BkLabel, &x);
	mem = symtab_insert(t, "foo", NsMember, BkMember, &x);
	expect(ord && lab && mem, "three namespaces, one spelling");
	expect(ord != lab && lab != mem && ord != mem, "distinct bindings");
	expect(symtab_lookup(t, "foo", NsLabel) == lab, "label lookup");
	expect(symtab_lookup(t, "foo", NsMember) == mem, "member lookup");

	symtab_free(t);
}

static void
test_leave_file_scope_is_noop(void)
{
	Symtab *t;
	Symbind *a;
	int v;

	v = 1;
	t = symtab_new();
	a = symtab_insert(t, "keep", NsOrdinary, BkObject, &v);
	symtab_leave_scope(t);
	expect(symtab_depth(t) == 0, "leave at file scope keeps depth 0");
	expect(symtab_lookup(t, "keep", NsOrdinary) == a, "file-scope binding survives");
	symtab_free(t);
}

int
main(void)
{
	test_insert_lookup();
	test_shadowing();
	test_nested_scopes();
	test_labels_and_members();
	test_leave_file_scope_is_noop();

	if(failures){
		fprintf(stderr, "test_symtab: %d/%d failed\n", failures, checks);
		return 1;
	}
	printf("test_symtab: %d checks ok\n", checks);
	return 0;
}
