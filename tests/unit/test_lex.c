/*
 * lex.c: keywords, identifiers and type names, integer/character/
 * string/rune constants, multi-character operators, comments, line
 * counting, and the C-compatibility reclassifications (checked through
 * a parse where they depend on context).
 */
#include "fe_harness.h"

/* the i-th token code of a lex run, -1 past the end */
static int
tok(Ferun *r, int i, ulong *val)
{
	char *l;
	int t;
	ulong v;

	for(l = r->text; (l = strstr(l, "tok ")) != NULL; l++) {
		if(i-- == 0) {
			if(sscanf(l, "tok %d %lu", &t, &v) != 2)
				return -1;
			if(val != nil)
				*val = v;
			return t;
		}
	}
	return -1;
}

static int
ntok(Ferun *r)
{
	int n;

	for(n = 0; tok(r, n, nil) >= 0; n++)
		;
	return n;
}

static void
keywords(void)
{
	static struct { char *w; int t; } kw[] = {
		{"adt", Tadt}, {"aggr", Taggregate}, {"alloc", Talloc},
		{"alt", Tselect}, {"become", Tbecome}, {"break", Tbreak},
		{"byte", Tchar}, {"case", Tcase}, {"chan", Tchannel},
		{"check", Tcheck}, {"continue", Tcontinue}, {"default", Tdefault},
		{"do", Tdo}, {"else", Telse}, {"extern", Textern},
		{"float", Tfloat}, {"for", Tfor}, {"goto", Tgoto}, {"if", Tif},
		{"int", Tint}, {"intern", Tintern}, {"lint", Tlint}, {"nil", Tnil},
		{"par", Tpar}, {"proc", Tprocess}, {"raise", Traise},
		{"rescue", Trescue}, {"return", Treturn}, {"sint", Tsint},
		{"switch", Tswitch}, {"task", Ttask}, {"tuple", Ttuple},
		{"typeof", Ttypeof}, {"uint", Tuint}, {"ulint", Tluint},
		{"unalloc", Tunalloc}, {"union", Tunion}, {"usint", Tsuint},
		{"void", Tvoid}, {"while", Twhile}, {"zerox", Tzerox},
		{"private", Tprivate},
	};
	char buf[64], what[96];
	Ferun r;
	unsigned i;

	for(i = 0; i < sizeof kw / sizeof kw[0]; i++) {
		snprintf(buf, sizeof buf, "%s\n", kw[i].w);
		fe_lex(buf, &r);
		snprintf(what, sizeof what, "keyword %s lexes as its token", kw[i].w);
		ck(!r.fatal && ntok(&r) == 1 && tok(&r, 0, nil) == kw[i].t, what);
	}
	fe_lex("adtx alts x_1 _y\n", &r);
	ck(ntok(&r) == 4 && tok(&r, 0, nil) == Tid && tok(&r, 1, nil) == Tid &&
		tok(&r, 3, nil) == Tid, "names that merely start like keywords are identifiers");
}

static void
constants(void)
{
	Ferun r;
	ulong v;

	fe_lex("42 0x2A 052 0 'A' '\\n' '\\\\' '\\0' 0xffffffffffffffff\n", &r);
	ck(ntok(&r) == 9, "nine constants");
	ck(tok(&r, 0, &v) == Tconst && v == 42, "decimal");
	ck(tok(&r, 1, &v) == Tconst && v == 42, "hexadecimal");
	ck(tok(&r, 2, &v) == Tconst && v == 42, "octal");
	ck(tok(&r, 3, &v) == Tconst && v == 0, "zero");
	ck(tok(&r, 4, &v) == Tconst && v == 'A', "character");
	ck(tok(&r, 5, &v) == Tconst && v == '\n', "escape \\n");
	ck(tok(&r, 6, &v) == Tconst && v == '\\', "escape \\\\");
	ck(tok(&r, 7, &v) == Tconst && v == 0, "escape \\0");
	ck(tok(&r, 8, &v) == Tconst && v == 0xffffffffffffffffUL, "64-bit hexadecimal");

	fe_lex("1.5 2e3 .25 \"str\" $\"r\"\n", &r);
	ck(ntok(&r) == 6, "floats, a string and a rune string lex");
	ck(tok(&r, 0, nil) == Tfconst && tok(&r, 1, nil) == Tfconst &&
		tok(&r, 2, nil) == Tfconst, "floating constants");
	ck(tok(&r, 3, nil) == Tstring, "string constant");
	ck(tok(&r, 4, nil) == '$' && tok(&r, 5, nil) == Tstring,
		"a rune string is `$' then a string (the grammar's term: '$' STRING_CONST)");
	fe_lex("10u 10UL 0x10l\n", &r);
	ck(ntok(&r) == 3 && tok(&r, 0, nil) == Tconst, "integer suffixes");
}

static void
operators(void)
{
	static struct { char *op; int t; } ops[] = {
		{"<-", Tcomm}, {"::", Titer}, {":=", Tvasgn}, {"->", Tindir},
		{"++", Tinc}, {"--", Tdec}, {"&&", Tandand}, {"||", Toror},
		{"==", Teq}, {"!=", Tneq}, {"<=", Tleq}, {">=", Tgeq},
		{"<<", Tlsh}, {">>", Trsh}, {"+=", Taddeq}, {"-=", Tsubeq},
		{"*=", Tmuleq}, {"/=", Tdiveq}, {"%=", Tmodeq}, {"<<=", Tlsheq},
		{">>=", Trsheq}, {"&=", Tandeq}, {"|=", Toreq}, {"^=", Txoreq},
	};
	char buf[32], what[64];
	Ferun r;
	unsigned i;

	for(i = 0; i < sizeof ops / sizeof ops[0]; i++) {
		snprintf(buf, sizeof buf, "a %s b\n", ops[i].op);
		fe_lex(buf, &r);
		snprintf(what, sizeof what, "operator %s", ops[i].op);
		ck(!r.fatal && ntok(&r) == 3 && tok(&r, 1, nil) == ops[i].t, what);
	}
	fe_lex("a<-=b\n", &r);
	ck(tok(&r, 1, nil) == Tcomm && tok(&r, 2, nil) == '=', "<-= is <- then =");
	fe_lex("!{ x }\n", &r);
	ck(tok(&r, 0, nil) == Tguard, "!{ opens a guarded block");
}

static void
lines(void)
{
	Ferun r;

	/* comments are the preprocessor's (reference manual 1.3) */
	fe_lex("a\n\n b\n\tc\n", &r);
	ck(ntok(&r) == 3, "white space separates tokens");
	ck(strstr(r.text, "line 5") != NULL, "newlines are counted");
}

static void
context(void)
{
	/* uint/lint are types in a type list, names only as a C typedef */
	accepts("tuple(lint, int) t;\nvoid main(void) { }\n",
		"tuple(lint, int): a reserved type word followed by a comma is a type");
	accepts("typedef int T;\nT x;\nvoid main(void) { T y; y = x; }\n",
		"a typedef name lexes as a type name");
	accepts("void main(void) { int check_x; check_x = 1; }\n",
		"a name containing a keyword is an identifier");
	refuses("void main(void) { int x; x = 08; }\n", "invalid digit",
		"08 is no octal constant (its 8 used to vanish)");
	refuses("void main(void) { int x; x = 0778; }\n", "invalid digit",
		"0778 is no octal constant");
}

int
main(void)
{
	keywords();
	constants();
	operators();
	lines();
	context();
	return fe_done("test_lex");
}
