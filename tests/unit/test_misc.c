#include <u.h>
#include <libc.h>
#include <bio.h>
#include <stdio.h>
#include <unistd.h>
#include "parl.h"
/*
 * extern, not nothing: this test links against $(ALEFLIB), which
 * already provides real storage for every Extern global from
 * whichever .c file owns it (misc.c owns not[]/inverted[]/treeop[],
 * decl.c owns sclass[], type.c owns typeasgn[] via tcom.h, globals.c
 * owns everything else that has no dedicated owner). Defining Extern
 * to nothing here - the trick globals.c/main.c use, since they're the
 * one TU meant to own that storage - would instead make this file
 * declare its *own*, bogus, tentative definition of every such array,
 * and with -fcommon that causes the linker to pull the owning .o out
 * of the archive again just to merge sizes, dragging in whatever else
 * that .o transitively needs along with it.
 */
#define Extern extern
#include "globl.h"
#include "y.tab.h"
#include "../../isa/isa_target.h"

/*
 * Test-harness stand-ins for the compiler driver's own diagnostics
 * (main.c: diag()/fatal()/warn()/yyerror()) - main.o is deliberately
 * excluded from $(ALEFLIB) (see the Makefile) precisely so it never
 * collides with this file's own main(), so every test provides these
 * itself. misc.c's kept functions only call diag(); fatal()/warn()/
 * yyerror() are needed only because misc.c's framesize() calls
 * decl.c's align() (pulling decl.o in), and decl.o - like most of the
 * ported compiler - calls fatal()/warn() on its own error paths, even
 * though this test never exercises them.
 */
/*
 * Real storage for the bison-generated yylval (y.tab.c/y.tab.o):
 * lex.o (pulled in for enter()/lookup(), which decl.o's fundecl()/
 * enterblock() need) writes through it on every token it produces.
 * y.tab.o itself is linked only into the real alefc binary (see the
 * Makefile) - the whole parser it drives calls into far more of the
 * compiler than any one unit test needs - so isolated tests that pull
 * lex.o still need this declaration satisfied on their own.
 */
YYSTYPE yylval;
YYLTYPE yylloc;	/* and its location (parl.y %locations) */

static int diag_calls;
static char diag_lastmsg[256];

void
diag(Node *n, char *fmt, ...)
{
	va_list arg;

	USED(n);
	diag_calls++;
	va_start(arg, fmt);
	vseprint(diag_lastmsg, diag_lastmsg+sizeof(diag_lastmsg), fmt, arg);
	va_end(arg);
}

void
warn(Node *n, char *fmt, ...)
{
	va_list arg;

	USED(n); USED(fmt);
	va_start(arg, fmt);
	va_end(arg);
}

void
fatal(char *fmt, ...)
{
	char buf[256];
	va_list arg;

	va_start(arg, fmt);
	vseprint(buf, buf+sizeof(buf), fmt, arg);
	va_end(arg);
	fprintf(stderr, "test_misc: fatal: %s\n", buf);
	abort();
}

void
yyerror(const CompilationContext *context, char *fmt, ...)
{
	char buf[256];
	va_list arg;

	USED(context);
	va_start(arg, fmt);
	vseprint(buf, buf+sizeof(buf), fmt, arg);
	va_end(arg);
	fprintf(stderr, "test_misc: yyerror: %s\n", buf);
	abort();
}

/* Minimal stand-ins for the real %T/%t/%V/%R/%L verbs (type2.c/8/output.c/
 * lex.c, none ported yet), just enough to make protoconv/nodeconv/ptree's
 * output checkable. */
static int
faketypeconv(Fmt *f)
{
	Type *t;

	t = va_arg(f->args, Type*);
	if(t == ZeroT)
		return fmtprint(f, "<no type>");
	return fmtprint(f, "T%d", t->type);
}

static int
fakeregconv(Fmt *f)
{
	int r;

	r = va_arg(f->args, int);
	return fmtprint(f, "R%d", r);
}

static int
fakelineconv(Fmt *f)
{
	long l;

	l = va_arg(f->args, long);
	return fmtprint(f, "%ld", l);
}

static int checks, failures;

static void
ck(int cond, const char *what)
{
	checks++;
	if(!cond) {
		failures++;
		fprintf(stderr, "FAIL: %s\n", what);
	}
}

static void
ckstr(const char *got, const char *want, const char *what)
{
	checks++;
	if(strcmp(got, want) != 0) {
		failures++;
		fprintf(stderr, "FAIL: %s: got %s, want %s\n", what, got, want);
	}
}

static Type IntType = { .type = TINT };
static Type FloatType = { .type = TFLOAT };

static void
init_test_types(void)
{
	CompilationContext context;
	const TargetInfo *info;

	memset(&context, 0, sizeof context);
	context.target = target_find("amd64-linux");
	info = target_data_model(context.target);
	context.target_info = info;
	kinit();
	typeinit(&context);
	IntType.align = info->int_align;
	IntType.size = info->int_size;
	FloatType.align = info->double_align;
	FloatType.size = info->double_size;
	builtype[TINT] = &IntType;
	builtype[TFLOAT] = &FloatType;
}

static void
test_listcount(void)
{
	Node leaf1, leaf2, leaf3, list1, list2;
	Node *vec[8];

	memset(&leaf1, 0, sizeof(Node)); leaf1.type = ONAME;
	memset(&leaf2, 0, sizeof(Node)); leaf2.type = ONAME;
	memset(&leaf3, 0, sizeof(Node)); leaf3.type = ONAME;
	memset(&list2, 0, sizeof(Node)); list2.type = OLIST; list2.left = &leaf2; list2.right = &leaf3;
	memset(&list1, 0, sizeof(Node)); list1.type = OLIST; list1.left = &leaf1; list1.right = &list2;

	veccnt = 0;
	listcount(ZeroN, (Node**)0);
	ck(veccnt == 0, "listcount(ZeroN) leaves veccnt untouched");

	veccnt = 0;
	listcount(&list1, (Node**)0);
	ck(veccnt == 3, "listcount counts 3 leaves without a vec");

	veccnt = 0;
	memset(vec, 0, sizeof(vec));
	listcount(&list1, vec);
	ck(veccnt == 3 && vec[0] == &leaf1 && vec[1] == &leaf2 && vec[2] == &leaf3,
		"listcount fills vec[] in left-to-right leaf order");
}

static void
test_notunion(void)
{
	Type scalar, arr, arrmember, un, unmember, adt, adtinnerok, adtinnerbad, adtinnerbadwrap, adtmember;

	memset(&scalar, 0, sizeof(Type));
	scalar.type = TINT;
	scalar.next = ZeroT;
	ck(notunion(&scalar) == 1, "notunion: plain scalar chain has no union/array");

	/*
	 * A ->next chain of length 1 (as above) never actually enters the
	 * loop body (it starts at t->next, which is already ZeroT), so it
	 * never exercises the switch's implicit default (a type matching
	 * none of TARRAY/TUNION/TADT/TAGGREGATE) either - do that here.
	 */
	{
		Type scalarmember;
		memset(&scalarmember, 0, sizeof(Type));
		scalarmember.type = TINT;
		scalar.next = &scalarmember;
		ck(notunion(&scalar) == 1,
			"notunion: a member matching none of the switch's cases is skipped over");
		scalar.next = ZeroT;
	}

	memset(&arrmember, 0, sizeof(Type));
	arrmember.type = TARRAY;
	memset(&arr, 0, sizeof(Type));
	arr.type = TINT;
	arr.next = &arrmember;
	ck(notunion(&arr) == 0, "notunion: TARRAY member disqualifies");

	memset(&unmember, 0, sizeof(Type));
	unmember.type = TUNION;
	memset(&un, 0, sizeof(Type));
	un.type = TINT;
	un.next = &unmember;
	ck(notunion(&un) == 0, "notunion: TUNION member disqualifies");

	/* TADT member recurses on member->next; make that recursion say "ok" */
	memset(&adtinnerok, 0, sizeof(Type));
	adtinnerok.type = TINT;
	adtinnerok.next = ZeroT;
	memset(&adtmember, 0, sizeof(Type));
	adtmember.type = TADT;
	adtmember.next = &adtinnerok;
	memset(&adt, 0, sizeof(Type));
	adt.type = TINT;
	adt.next = &adtmember;
	ck(notunion(&adt) == 1, "notunion: TADT member whose own chain is clean stays ok");

	/*
	 * ... and make the recursion say "no" via a nested TARRAY.
	 * notunion(x) only ever inspects x->next onward (never x itself),
	 * so reaching a TARRAY through the TADT recursion needs one more
	 * link: adtmember.next (what gets recursed into) must itself have
	 * a ->next that is TARRAY-typed.
	 */
	memset(&adtinnerbad, 0, sizeof(Type));
	adtinnerbad.type = TARRAY;
	memset(&adtinnerbadwrap, 0, sizeof(Type));
	adtinnerbadwrap.next = &adtinnerbad;
	adtmember.next = &adtinnerbadwrap;
	ck(notunion(&adt) == 0, "notunion: TADT member whose own chain has TARRAY fails");
}

static void
test_dupn(void)
{
	Node n, *d;

	memset(&n, 0, sizeof(Node));
	n.type = OADD;
	n.srcline = 42;
	d = dupn(&n);
	ck(d != &n, "dupn returns a distinct pointer");
	ck(d->type == OADD && d->srcline == 42, "dupn copies field values");
}

static void
test_an(void)
{
	Node *n;
	int nodes0 = stats.nodes;

	line = 7;
	newflag = 0;
	n = an(OADD, ZeroN, ZeroN);
	ck(n->type == OADD, "an sets type");
	ck(n->left == ZeroN && n->right == ZeroN, "an sets left/right from args");
	ck(n->srcline == 7, "an stamps srcline from the `line` global");
	ck(newflag == 1, "an sets newflag");
	ck(stats.nodes == nodes0+1, "an increments stats.nodes");
}

static void
test_abt_at_ati(void)
{
	Type *t, *t2;
	Tinfo *ti;

	builtype[TINT] = &IntType;
	builtype[TFLOAT] = &FloatType;

	t = abt(TINT);
	ck(t->type == TINT && t->nbuf == 0, "abt sets type and nbuf");

	t = at(TINT, ZeroT);
	ck(t->type == TINT, "at sets type");
	ck(t->size == IntType.size && t->align == IntType.align, "at copies size/align from builtype[]");
	ck(t->class == 0, "at: next==ZeroT leaves class untouched (0)");

	t2 = at(TFLOAT, t);
	ck(t2->next == t, "at links ->next to the given type");
	ck(t2->class == t->class, "at: next!=ZeroT inherits ->class from next");

	ti = ati(t, 5);
	ck(ti->t == t && ti->class == 5 && ti->offset == 0, "ati sets t/class/offset");
}

static void
test_stknode(void)
{
	Node *a, *b;
	ulong before;

	before = stmp;
	a = stknode(&IntType);
	ck(a->type == ONAME, "stknode builds an ONAME node");
	ck(a->t == &IntType, "stknode sets ->t to the given type");
	ck(a->ti != 0 && a->ti->t == &IntType && a->ti->class == Automatic,
		"stknode's Tinfo is Automatic-class, for the given type");
	ck(a->sym != 0 && a->sym->name != 0 && a->sym->name[0] == '.' && a->sym->name[1] == 't',
		"stknode names the symbol \".t<n>\"");
	ck(stmp == before+1, "stknode bumps the shared stmp counter");

	b = stknode(&IntType);
	ck(strcmp(a->sym->name, b->sym->name) != 0,
		"stknode gives each temporary a distinct name");
}

static void
test_addarg(void)
{
	Node call, arg0, newarg, node1, node2, newarg2;
	Node *copy;

	/*
	 * addarg() mutates its target node IN PLACE into an OLIST wrapper
	 * (target.type = OLIST; target.left = the new arg; target.right =
	 * a fresh copy of what the target used to hold) - it never
	 * reassigns call.right itself.
	 */
	memset(&call, 0, sizeof(Node));
	memset(&arg0, 0, sizeof(Node));
	arg0.type = ONAME;
	arg0.srcline = 9;
	call.right = &arg0;
	memset(&newarg, 0, sizeof(Node));
	addarg(&call, &newarg);
	ck(call.right == &arg0, "addarg: call.right the pointer itself is never reassigned");
	ck(arg0.type == OLIST && arg0.left == &newarg, "addarg splices the new arg in as arg0.left");
	copy = arg0.right;
	ck(copy != ZeroN && copy != &arg0 && copy->type == ONAME && copy->srcline == 9 && copy->t == ZeroT,
		"addarg moves arg0's old contents into a fresh OLIST-right copy (t cleared)");

	/*
	 * n->right already OLIST: the while loop walks n->left (not
	 * n->right) past OLIST nodes to find the most recently spliced-in
	 * argument, then wraps *that* one - mirroring how repeated
	 * addarg() calls on the same call node grow the list.
	 */
	memset(&call, 0, sizeof(Node));
	memset(&node2, 0, sizeof(Node));
	node2.type = ONAME;
	memset(&node1, 0, sizeof(Node));
	node1.type = OLIST;
	node1.left = &node2;
	call.right = &node1;
	memset(&newarg2, 0, sizeof(Node));
	addarg(&call, &newarg2);
	ck(call.right == &node1 && node1.type == OLIST && node1.left == &node2,
		"addarg: the pre-existing OLIST spine node is left as-is");
	ck(node2.type == OLIST && node2.left == &newarg2,
		"addarg: walks ->left past OLIST to the real leaf and wraps that instead");
}

static void
test_relop_tables(void)
{
	ck(not[OEQ] == ONEQ && not[ONEQ] == OEQ, "not[]: OEQ/ONEQ are mutual complements");
	ck(not[OLT] == OGEQ && not[OGEQ] == OLT, "not[]: OLT/OGEQ are mutual complements");
	ck(not[OADD] == 0, "not[]: an unrelated opcode defaults to 0");

	ck(inverted[OLEQ] == OGEQ && inverted[OGEQ] == OLEQ, "inverted[]: OLEQ/OGEQ swap </> sense");
	ck(inverted[OEQ] == OEQ, "inverted[]: OEQ is its own inverse");
}

static void
test_treeop(void)
{
	ckstr(treeop[OADD], "OADD", "treeop[OADD]");
	ckstr(treeop[OVASGN], "OVASGN", "treeop[OVASGN] (last entry)");
}

static Sym symfoo = { "foo", 0, 0, 0, 0, 0, 0 };

static void
test_protoconv(void)
{
	Node fn, p1, p2, tail;
	Type fnt;
	char buf[512];

	fmtinstall('T', faketypeconv);
	fmtinstall('P', protoconv);

	/* protoconv prints the *return* type via n->t->next, not n->t itself */
	memset(&fnt, 0, sizeof(Type));
	fnt.next = &IntType;

	/* void argument list */
	memset(&fn, 0, sizeof(Node));
	fn.t = &fnt;
	fn.sym = &symfoo;
	fn.left = 0;
	sprint(buf, "%P", &fn);
	ckstr(buf, "T3 foo(void)", "protoconv: no args prints \"void\"");

	/* two args: p1 (ONAME), then an OLIST tail holding p2 (OPROTO) */
	memset(&p2, 0, sizeof(Node));
	p2.type = OPROTO;
	p2.t = &FloatType;
	memset(&tail, 0, sizeof(Node));
	tail.type = OLIST;
	tail.left = &p2;
	memset(&p1, 0, sizeof(Node));
	p1.type = ONAME;
	p1.t = &IntType;
	p1.left = &p1;	/* pargs() only reads n->type/n->t on non-OLIST nodes */
	p1.right = &tail;

	/* pargs() itself walks n->right expecting an OLIST spine like the one
	 * addarg() builds; wire fn.left -> p1 -> (OLIST) tail -> p2 the same
	 * way, via a small OLIST wrapper so pargs's own OLIST case is hit too. */
	{
		Node wrap;
		memset(&wrap, 0, sizeof(Node));
		wrap.type = OLIST;
		wrap.left = &p1;
		wrap.right = &tail;
		fn.left = &wrap;
	}
	sprint(buf, "%P", &fn);
	ckstr(buf, "T3 foo(T3, T8)", "protoconv: two args formatted and comma-joined");

	/* a single OVARARG "..." argument */
	{
		Node va;
		memset(&va, 0, sizeof(Node));
		va.type = OVARARG;
		fn.left = &va;
	}
	sprint(buf, "%P", &fn);
	ckstr(buf, "T3 foo(...)", "protoconv: OVARARG prints the literal \"...\"");
}

static void
test_nodeconv(void)
{
	Node n;
	char buf[256];

	fmtinstall('T', faketypeconv);
	fmtinstall('R', fakeregconv);
	fmtinstall('N', nodeconv);

	sprint(buf, "%N", ZeroN);
	ckstr(buf, "ZeroN", "nodeconv: nil Node* prints \"ZeroN\"");

	memset(&n, 0, sizeof(Node));
	n.type = OADD;
	n.t = &IntType;
	sprint(buf, "%N", &n);
	ckstr(buf, "OADD [0,0] T3", "nodeconv: default case prints \"%T\"");

	memset(&n, 0, sizeof(Node));
	n.type = ODOT;
	n.t = &IntType;
	n.sym = &symfoo;
	sprint(buf, "%N", &n);
	ckstr(buf, "ODOT [0,0] T3 'foo'", "nodeconv: ODOT prints type and symbol name");

	memset(&n, 0, sizeof(Node));
	n.type = OREGISTER;
	n.reg = 3;
	sprint(buf, "%N", &n);
	ckstr(buf, "OREGISTER [0,0] <R3>", "nodeconv: OREGISTER prints <%R>");

	memset(&n, 0, sizeof(Node));
	n.type = OINDREG;
	n.reg = 2;
	n.ival = 8;
	sprint(buf, "%N", &n);
	ckstr(buf, "OINDREG [0,0] 8<R2>", "nodeconv: OINDREG prints offset<%R>");

	memset(&n, 0, sizeof(Node));
	n.type = OCONST;
	n.t = &FloatType;
	n.fval = 1.5f;
	sprint(buf, "%N", &n);
	ckstr(buf, "OCONST [0,0] T8 '1.5'", "nodeconv: OCONST/TFLOAT prints %g of fval");

	memset(&n, 0, sizeof(Node));
	n.type = OCONST;
	n.t = &IntType;
	n.t->type = TLINT;
	n.ival = 123456789012345LL;
	sprint(buf, "%N", &n);
	ckstr(buf, "OCONST [0,0] T1 '123456789012345'", "nodeconv: OCONST/TLINT prints %lld of ival");
	n.t->type = TINT; /* restore: IntType is shared across tests */

	memset(&n, 0, sizeof(Node));
	n.type = OCONST;
	n.t = &IntType;
	n.ival = 7;
	sprint(buf, "%N", &n);
	ckstr(buf, "OCONST [0,0] T3 '7'", "nodeconv: OCONST/TINT prints %ld of ival");

	memset(&n, 0, sizeof(Node));
	n.type = ONAME;
	n.t = &IntType;
	n.sym = 0;
	sprint(buf, "%N", &n);
	ckstr(buf, "ONAME [0,0] .frame T3", "nodeconv: ONAME with sym==0 is a frame temp");

	memset(&n, 0, sizeof(Node));
	n.type = ONAME;
	n.t = &IntType;
	n.sym = &symfoo;
	sprint(buf, "%N", &n);
	ckstr(buf, "ONAME [0,0] T3 'foo'", "nodeconv: ONAME with a symbol prints its name");

	/* OCONST's inner switch has its own default: any type besides the
	 * arithmetic/pointer ones explicitly cased (TVOID here) */
	memset(&n, 0, sizeof(Node));
	n.type = OCONST;
	n.t = &IntType;
	n.t->type = TVOID;
	sprint(buf, "%N", &n);
	ckstr(buf, "OCONST [0,0] T15", "nodeconv: OCONST's inner default case prints just \"%T\"");
	n.t->type = TINT; /* restore: IntType is shared across tests */
}

/*
 * ptree() calls this file's print(), which - Plan9 style - writes
 * straight to fd 1, bypassing C's buffered stdio FILE*; so capturing
 * its output means swapping fd 1 itself, not freopen()ing `stdout`.
 * `dup` is #defined to p9dup(old, new) (Plan9's two-argument dup,
 * i.e. POSIX dup2) by libc.h, so the save/restore below just uses
 * dup2 directly throughout instead.
 */
/* Redirect fd 1 to a temp file, run fn(arg, depth), and return what
 * landed there (NUL-terminated, truncated to cap-1 bytes). */
static void
capture_ptree(Node *n, int depth, char *out, size_t cap)
{
	char path[] = "/tmp/alef_test_ptree_XXXXXX";
	int fd, fd1save, hi;
	size_t got;
	FILE *fp;

	fd = mkstemp(path);
	ck(fd >= 0, "ptree test: mkstemp succeeded");

	fd1save = -1;
	for(hi = 64; hi < 256; hi++)
		if(dup2(1, hi) >= 0) {
			fd1save = hi;
			break;
		}
	ck(fd1save >= 0, "ptree test: saved a copy of fd 1");
	dup2(fd, 1);
	close(fd);

	ptree(n, depth);

	dup2(fd1save, 1);
	close(fd1save);

	fp = fopen(path, "r");
	got = fp ? fread(out, 1, cap-1, fp) : 0;
	if(fp)
		fclose(fp);
	out[got] = 0;
	remove(path);
}

static void
test_ptree(void)
{
	Node leaf, root, olist;
	char buf[512];

	fmtinstall('T', faketypeconv);
	fmtinstall('N', nodeconv);
	fmtinstall('L', fakelineconv);

	memset(&leaf, 0, sizeof(Node));
	leaf.type = ONAME;
	leaf.t = &IntType;
	leaf.srcline = 3;
	memset(&root, 0, sizeof(Node));
	root.type = OADD;
	root.t = &IntType;
	root.srcline = 1;
	root.left = &leaf;
	root.right = ZeroN;

	flag['t'] = 0;
	capture_ptree(&root, 0, buf, sizeof(buf));
	ck(strstr(buf, "OADD") != 0, "ptree: root line mentions OADD");
	ck(strstr(buf, "ONAME") != 0, "ptree: leaf line mentions ONAME");
	ck(strstr(buf, "     ") != 0 && strstr(buf, "Z\n") != 0,
		"ptree: the ZeroN right child prints the \"Z\" placeholder line");

	/*
	 * opt('t')==1 && n->type==OLIST: ptree skips printing/depth for
	 * the OLIST spine node itself and just recurses straight into its
	 * two children.
	 */
	memset(&olist, 0, sizeof(Node));
	olist.type = OLIST;
	olist.left = &leaf;
	olist.right = ZeroN;
	flag['t'] = 1;
	capture_ptree(&olist, 0, buf, sizeof(buf));
	ck(strstr(buf, "OLIST") == 0, "ptree: opt('t') skips printing the OLIST node itself");
	ck(strstr(buf, "ONAME") != 0, "ptree: opt('t') still recurses into OLIST's left child");
	flag['t'] = 0;
}

/*
 * lex.c's own Lconv() (the real %L formatter, main.c's own
 * fmtinstall('L', Lconv)) walks `hist` - a linked list built entirely
 * by linehist(), one entry per real cpp `# N "file"` line marker -
 * to turn a raw, monotonically increasing physical-line count back
 * into a real "file:line" string. A real, confirmed gap this session
 * found self-hosting this project's own compiler through itself
 * (Makefile.alef): Lconv()'s own local `a[HISTSZ]` array is never
 * initialized, and its `.ldel`/`.idel` fields are only ever written
 * from inside the "#line directive, not #pragma" branch, for
 * whichever nesting depth is CURRENT at that exact moment - a depth
 * that gets pushed (linehist(name, 0), a "beginning of file" entry)
 * and then immediately pushed PAST again, with no intervening
 * same-depth `#line` update, leaves that depth's `.ldel`/`.idel` as
 * indeterminate stack garbage forever. Real system cpp's own
 * synthetic preamble (`<built-in>`, `<command-line>`, both perfectly
 * ordinary line-0 "beginning of file" markers) does exactly this on
 * literally every real compilation - self-hosting's own trigger,
 * unmodified: `build/alefc -6 ... build/y.tab.c` reporting
 * `build/y.tab.c:1108: /usr/include/stdc-predef.h:1:
 * <built-in>:-93978190736876: .../build/y.tab.c:-93978190736685:
 * .../build/y.tab.c:-93978190736494: (fatal compiler problem) ...` -
 * three of five frames reading raw uninitialized stack bytes as a
 * `long` line delta. This test reproduces the exact triggering shape
 * directly against the real `hist`/linehist()/Lconv() machinery
 * (bypassing the whole compiler pipeline, real cpp included) and
 * checks the fix (zeroing `a[]` up front in Lconv()): every reported
 * line number must come back as a small, sane, NON-NEGATIVE integer -
 * never the wildly out-of-range garbage a `long`'s worth of
 * uninitialized stack bytes would print as.
 */
static void
test_lconv_no_uninit_garbage(void)
{
	Hist *savehist, *saveehist;
	int savenewflag;
	char *s, *p;
	int allsane;

	savehist = hist;
	saveehist = ehist;
	savenewflag = newflag;

	hist = H;
	ehist = H;
	newflag = 0;

	/* Same shape as a real translation unit's own opening frames:
	 * the main file pushed twice (bison's own y.tab.c does this via
	 * its own first two #line switches), then cpp's own synthetic
	 * <built-in>/<command-line> preamble pushed straight through with
	 * no intervening same-depth #line update - the exact pattern
	 * that left three of Lconv()'s five frames uninitialized. */
	linehist("a.c", 0);
	linehist("a.c", 0);
	linehist("<built-in>", 0);
	linehist("<command-line>", 0);
	linehist("<command-line>", 0);

	fmtinstall('L', Lconv);
	s = smprint("%L", 100L);
	ck(s != nil, "Lconv: smprint returns a string");

	/*
	 * Only a '-' immediately after a ':' is a negative LINE NUMBER
	 * (the garbage this test guards against) - a bare '-' can
	 * legitimately appear inside a real filename otherwise (this
	 * test's own "<command-line>" frame, cpp's real synthetic name
	 * for one of its preamble pseudo-files, is exactly such a case).
	 */
	allsane = 1;
	if(s != nil) {
		p = s;
		while(*p) {
			if(*p == ':' && *(p+1) == '-') {
				allsane = 0;
				break;
			}
			p++;
		}
	}
	ck(allsane, "Lconv: no negative (garbage) line number appears in the location string");
	if(!allsane)
		fprintf(stderr, "  Lconv output: %s\n", s);

	if(s != nil)
		free(s);

	fmtinstall('L', fakelineconv);
	hist = savehist;
	ehist = saveehist;
	newflag = savenewflag;
}

static void
test_chkchan_chklval(void)
{
	Node n;

	memset(&n, 0, sizeof(Node));

	diag_calls = 0;
	ck(chkchan(&n, "connect") == 0, "chkchan: \"connect\" is legal");
	ck(diag_calls == 0, "chkchan: legal op doesn't call diag");

	diag_calls = 0;
	ck(chkchan(&n, "announce") == 0, "chkchan: \"announce\" is legal");
	ck(diag_calls == 0, "chkchan: legal op doesn't call diag");

	diag_calls = 0;
	ck(chkchan(&n, "bogus") == 1, "chkchan: unknown op is illegal");
	ck(diag_calls == 1, "chkchan: illegal op calls diag exactly once");

	n.islval = 1;
	diag_calls = 0;
	ck(chklval(&n) == 0, "chklval: an l-value passes");
	ck(diag_calls == 0, "chklval: l-value doesn't call diag");

	n.islval = 0;
	diag_calls = 0;
	ck(chklval(&n) == 1, "chklval: a non-l-value fails");
	ck(diag_calls == 1, "chklval: non-l-value calls diag exactly once");
}

/* The target-safe assembler spelling of a symbol (isa/isa_target.h). */
static void
test_target_asm_name(void)
{
	const IsaTarget *isa;
	char *cached;

	isa = target_load("riscv64");
	ck(target_asm_name_size(isa, "a0") == strlen(".alefsym.a0") + 1,
		"assembler-name API reports the required escaped size");
	cached = target_asm_name_cached(isa, "a0");
	ck(cached != nil && strcmp(cached, ".alefsym.a0") == 0,
		"cached assembler name escapes a target register");
	ck(target_asm_name_cached(isa, "a0") == cached,
		"cached assembler name has stable storage");
	ck(strcmp(target_asm_name_cached(isa, "counter"), "counter") == 0,
		"assembler name preserves a non-register symbol");
	ck(strcmp(target_asm_name_cached(isa, "_a0"), "_a0") == 0,
		"cached register escape cannot collide with a valid underscored identifier");
	ck(target_asm_name_size(isa, ".alefsym.a0") == 0 &&
	   target_asm_name_cached(isa, ".alefsym.a0") == nil,
		"reserved escape namespace rejects a synthetic-name collision");
	target_asm_name_cache_clear(isa);

	isa = target_load("z80");
	ck(strcmp(target_asm_name_cached(isa, "HL"), ".alefsym.HL") == 0,
		"cached assembler name handles a case-insensitive Z80 register");
	ck(strcmp(target_asm_name_cached(isa, "_HL"), "_HL") == 0,
		"cached Z80 register escape remains distinct from valid identifiers");
	target_asm_name_cache_clear(isa);
}

/*
 * void, not int: libc.h #defines main to p9main, and the real main()
 * (libalef/rt/common/fmt/main.c) unconditionally calls exits("main") - a
 * nonzero exit - once p9main returns, on the Plan9 assumption that a
 * well-behaved program always calls exits() itself instead of
 * falling off the end of main. exits() never returns (it's the
 * process-terminating syscall underneath), so this must be the last
 * thing this function does.
 */
void main(void);

void
main(void)
{
	init_test_types();
	test_listcount();
	test_notunion();
	test_dupn();
	test_an();
	test_abt_at_ati();
	test_stknode();
	test_addarg();
	test_relop_tables();
	test_treeop();
	test_protoconv();
	test_nodeconv();
	test_ptree();
	test_lconv_no_uninit_garbage();
	test_chkchan_chklval();
	test_target_asm_name();

	printf("%d/%d checks passed\n", checks - failures, checks);
	exits(failures != 0 ? "test failures" : 0);
}
