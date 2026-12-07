/*
 * type3.c: complex types - aggr/union/adt layout (buildtype), unnamed
 * member promotion, tuples and their shape rules, typeof narrowing,
 * parameterized adts, and typesig(): equal for equal types, different
 * for different ones (the 31-bit FNV-1a hash).
 */
#include "fe_harness.h"

static void
layout(void)
{
	static char *names[] = {"A", "B", "U", "C"};
	Sym *s;
	Type *t, *m;
	unsigned i;

	for(i = 0; i < sizeof names / sizeof names[0]; i++) {
		s = lookup(names[i]);
		t = s != nil ? s->ltype : nil;
		if(t == nil) {
			fe_say("%s missing", names[i]);
			continue;
		}
		fe_say("%s size %d", names[i], t->size);
		for(m = t->next; m != nil; m = m->member)
			if(m->tag != nil)
				fe_say("%s.%s off %d", names[i], m->tag->name, m->offset);
	}
}

static void
sigs(void)
{
	Sym *a, *b, *c, *d;

	a = lookup("S1");
	b = lookup("S2");
	c = lookup("S3");
	d = lookup("S4");
	if(a == nil || b == nil || c == nil || d == nil) {
		fe_say("missing");
		return;
	}
	fe_say("S1==S1 %d", typesig(a->ltype) == typesig(a->ltype));
	fe_say("S1!=S2 %d", typesig(a->ltype) != typesig(b->ltype));	/* same shape, other name */
	fe_say("S1!=S3 %d", typesig(a->ltype) != typesig(c->ltype));	/* other shape */
	fe_say("A19!=A22 %d", typesig(c->ltype) != typesig(d->ltype));
	fe_say("nonneg %d", (long)typesig(a->ltype) >= 0 && typesig(a->ltype) <= 0x7fffffffUL);
}

static void
aggregates(void)
{
	char *src =
		"aggr A { byte c; int i; lint l; };\n"
		"aggr B { A; byte d; };\n"
		"union U { byte c; lint l; };\n"
		"aggr C { int a[3]; byte b; };\n"
		"void main(void) { }\n";

	reports(src, layout, "A size 16", "aggr size with padding");
	reports(src, layout, "A.i off 4", "int member aligned to 4");
	reports(src, layout, "A.l off 8", "lint member aligned to 8");
	reports(src, layout, "B size 24", "unnamed member then a byte, padded");
	reports(src, layout, "U size 8", "union: the largest member");
	reports(src, layout, "C size 16", "array member");
	accepts("aggr P { int x; };\naggr Q { P; };\nint f(P p) { return p.x; }\nvoid main(void) { Q q; q.x = 1; f(q); }\n",
		"promotion to the unnamed member in a call");
}

static void
tuples(void)
{
	accepts("void main(void) { int a; byte *s; (a, s) = (1, \"x\"); }\n", "tuple assignment");
	accepts("aggr X { int a; byte b; };\nvoid main(void) { X x; byte c; x = (10, c); x = (X)(10, 1.5); }\n",
		"tuple into aggr: exact, and converted by a cast");
	refuses("aggr X { int a; byte *b; };\nvoid main(void) { X x; x = (1, 2, 3); }\n", nil,
		"a tuple with too many members");
	accepts("aggr In { int a; int b; };\naggr Out { int x; In in; };\nvoid main(void) { Out o; o = (1, {2, 3}); }\n",
		"a nested tuple constructor");
	refuses("void main(void) { int a, b; (a, b) = 5; }\n", nil, "destructuring a scalar");
}

static void
polys(void)
{
	accepts("typedef P;\naggr Pt { int x; };\nint f(P v) { typeof v { case int: return v; case Pt: return v.x; default: return 0; } }\nvoid main(void) { }\n",
		"typeof narrows in each case");
	refuses("typedef P;\nvoid f(P v) { typeof v { case int: break; case int: break; } }\n", nil,
		"a typeof with the same type twice");
	accepts("adt S[T] { extern T v; };\nvoid main(void) { S[int] a; S b; int i; a.v = 1; i := a.v; b.v = (alloc T)2; }\n",
		"bound and unbound parameterized adt");
	reports("aggr S1 { int x; };\naggr S2 { int x; };\naggr S3 { byte x; };\naggr S4 { byte x; };\nvoid main(void) { }\n",
		sigs, "S1==S1 1", "a type's signature is stable");
	reports("aggr S1 { int x; };\naggr S2 { int x; };\naggr S3 { byte x; };\naggr S4 { byte x; };\nvoid main(void) { }\n",
		sigs, "S1!=S2 1", "the name is part of the signature");
	reports("aggr S1 { int x; };\naggr S2 { int x; };\naggr S3 { byte x; };\naggr S4 { byte x; };\nvoid main(void) { }\n",
		sigs, "S1!=S3 1", "the shape is part of the signature");
	reports("aggr S1 { int x; };\naggr S2 { int x; };\naggr S3 { int v; };\naggr S4 { int v; };\nvoid main(void) { }\n",
		sigs, "nonneg 1", "a signature is a non-negative int");
}

static void
collide(void)
{
	Sym *a, *b;

	a = lookup("A19");
	b = lookup("A22");
	fe_say("differ %d", a != nil && b != nil && typesig(a->ltype) != typesig(b->ltype));
}

int
main(void)
{
	aggregates();
	tuples();
	polys();
	reports("aggr A19 { int v; };\naggr A22 { int v; };\nvoid main(void) { }\n", collide,
		"differ 1", "A19 and A22 no longer collide (the old sig*7 + c hash)");
	return fe_done("test_type3");
}
