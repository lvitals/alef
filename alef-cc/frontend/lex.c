/*
 * Ported from Plan9-Archive/alef sys/src/alef/port/lex.c: the lexer,
 * symbol table (enter/lookup/ltytosym), and #line/#pragma handling.
 *
 * Port notes:
 *  - mkstring() had a stray, unconditional `print("FMT: '%s'\n",
 *    fmt);` right before formatting every string - not gated by any
 *    -d/-p flag, so it would spam that debug line to stdout on every
 *    single string literal or file-inclusion message the compiler
 *    ever builds. A leftover from debugging this function, not a
 *    real diagnostic; dropped.
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include <ctype.h>
#define Extern extern
#include "parl.h"
#include "globl.h"
#include "y.tab.h"

/*
 * Every character the lexer reads goes through lexgetc()/lexungetc(), which
 * keep the physical (preprocessed) line read so far: a token's column is
 * its length when the token starts, and with keepcpplines each finished
 * line is kept for cppline() (-fsanitize= maps a column back to the
 * source line it came from).
 */
static int lexgetc(Biobuf*);
static int lexungetc(Biobuf*);
static int lexeof;		/* the last lexgetc() was the end of the input */
static int asmblock(void);
#define Bgetc(b)	lexgetc(b)
#define Bungetc(b)	lexungetc(b)

static char	*curl, *prevl;		/* this physical line so far, the last one */
static int	ncurl, ncapcurl, nprevl, ncapprevl;
static int	pendingnl;		/* '\n' read, its line not finished yet */
static long	physline = 1;		/* the physical line curl is */
static char	**cpplines;		/* kept lines, by physical line */
static long	ncpplines;
static long	toklinepos;		/* the current token's line and column */
static int	tokcolpos;

static void
growline(char **b, int *cap, int need)
{
	if(need <= *cap)
		return;
	*cap = need < 128 ? 128 : need * 2;
	*b = realloc(*b, *cap);
	if(*b == nil)
		fatal("out of memory for a source line");
}

/* The line just read is finished: keep it, start the next. */
static void
finishline(void)
{
	char *t;
	int n;

	if(keepcpplines) {
		if(physline >= ncpplines) {
			long k = ncpplines;

			ncpplines = physline < 1024 ? 1024 : physline * 2;
			cpplines = realloc(cpplines, ncpplines * sizeof cpplines[0]);
			if(cpplines == nil)
				fatal("out of memory for source lines");
			while(k < ncpplines)
				cpplines[k++] = nil;
		}
		free(cpplines[physline]);
		cpplines[physline] = malloc(ncurl + 1);
		if(cpplines[physline] == nil)
			fatal("out of memory for a source line");
		memmove(cpplines[physline], curl, ncurl);
		cpplines[physline][ncurl] = 0;
	}
	t = prevl; prevl = curl; curl = t;
	n = ncapprevl; ncapprevl = ncapcurl; ncapcurl = n;
	nprevl = ncurl;
	ncurl = 0;
	physline++;
	pendingnl = 0;
}

static int
lexgetc(Biobuf *b)
{
	int c;

	c = (Bgetc)(b);
	if(c < 0)
		return lexeof = 1, c;
	lexeof = 0;
	if(pendingnl)
		finishline();
	if(c == '\n')
		pendingnl = 1;
	else {
		growline(&curl, &ncapcurl, ncurl + 1);
		curl[ncurl++] = c;
	}
	return c;
}

static int
lexungetc(Biobuf *b)
{
	char *t;
	int n;

	/* after the end there is nothing to give back: Bungetc() would
	 * step back over the last character and read it again forever */
	if(lexeof)
		return 0;
	if(pendingnl)
		pendingnl = 0;
	else if(ncurl > 0)
		ncurl--;
	else if(physline > 1) {
		/* back over the newline that finished the last line */
		t = prevl; prevl = curl; curl = t;
		n = ncapprevl; ncapprevl = ncapcurl; ncapcurl = n;
		ncurl = nprevl;
		physline--;
	}
	return (Bungetc)(b);
}

/* The preprocessed text of physical line l (keepcpplines), or nil. */
char*
cppline(long l)
{
	if(l == physline && !pendingnl) {
		growline(&curl, &ncapcurl, ncurl + 1);
		curl[ncurl] = 0;
		return curl;
	}
	if(l <= 0 || l >= ncpplines)
		return nil;
	return cpplines[l];
}

/* libc.h aliases strtod to the Plan 9 fmt routine (decimal only, and it TRUNCATES
 * instead of rounding to nearest); float literals need the real, correctly
 * rounded C library ones. */
#undef strtod
extern double strtod(const char*, char**);
extern float strtof(const char*, char**);

#ifdef __LDBL_MANT_DIG__
#define LDBL_MANT_DIG_ __LDBL_MANT_DIG__
#else
#define LDBL_MANT_DIG_ 64
#endif

struct keywd
{
	char	*name;
	int	terminal;
}
keywds[] =
{
	{"adt",	Tadt},
	{"aggr",	Taggregate},
	{"alloc",	Talloc},
	{"alt",	Tselect},
	{"_Bool",	Tbool},		/* C99 `_Bool`: xtname builds TCHAR
					 * storage with Type.isbool set so
					 * assignment/return/cast apply ISO
					 * 6.3.1.2 (`!= 0`), not a byte
					 * truncate. stdbool.h's `bool` is a
					 * #define onto this keyword. */
	{"__typeof",	Tgnutypeof},	/* GNU `__typeof(id)` type specifier -
					 * only the `extern __typeof(old) new`
					 * alias-declaration form (parl.y) */
	{"__typeof__",	Tgnutypeof},
	{"__auto_type",	Tautotype},	/* GNU: the declarator's initializer's type */
	{"__builtin_va_list",	Tbuiltinvalist},	/* GCC/Clang compiler
					 * builtin type, not a real declaration
					 * - musl's own real <bits/alltypes.h>,
					 * `typedef __builtin_va_list va_list;`
					 * (real trigger for <stdarg.h>/
					 * <stdio.h>/<wchar.h>). `xtname`'s own
					 * matching alternative (parl.y) builds
					 * the SAME 24-byte layout
					 * `include/cshim/stdarg.h`'s own real,
					 * already-tested `aggr va_list { byte
					 * b[24]; }` does (native.c's real
					 * System-V register-save-area varargs
					 * ABI needs this exact size/shape) -
					 * `builtinvalisttype()` (decl.c)
					 * constructs it directly in C, reusing
					 * `buildtype()`/`simpledecl()`, the
					 * SAME functions the parser itself
					 * calls for a real `aggr {...}` body,
					 * rather than re-deriving the layout by
					 * hand. Cached (built once, same Type*
					 * every time) so multiple mentions in
					 * one file share one real type, the
					 * same way `builtype[]`'s own basic
					 * types already do. */
	{"become",	Tbecome},
	{"break",	Tbreak},
	{"byte",	Tchar},
	{"case",	Tcase},
	{"chan",	Tchannel},
	{"char",	Tchar},		/* C synonym for `byte` - both are
					 * unsigned char at the C level (see
					 * cemit.c's ctypename()), so there is
					 * no separate signed-char type to map
					 * `signed char` onto - see xtname's
					 * own port note in parl.y. */
	{"check",	Tcheck},
	{"_Atomic",	Tcqual},	/* C11 → Qatomic; `_Atomic(T)` in yylex() */
	{"__const",	Tcqual},	/* GNU spellings of const */
	{"__const__",	Tcqual},
	{"const",	Tcqual},	/* C type qualifier — see Type.qual / withqual() */
	{"_Complex",	Tcomplex},	/* C99 complex: see complextype() (decl.c) */
	{"continue",	Tcontinue},
	{"default",	Tdefault},
	{"do",	Tdo},
	{"double",	Tfloat},	/* C synonym for `float` - both are
					 * C `double` already (ctypename()) */
	{"else",	Telse},
	{"enum",	Tset},
	{"extern",	Textern},
	{"float",	Tfloat},
	{"for",	Tfor},
	{"goto",	Tgoto},
	{"if",	Tif},
	{"inline",	Tcqual},	/* C99 function specifier - accepted and
					 * ignored, same as `const`'s own note:
					 * this port never inlines OR fails to,
					 * differently based on it - the real
					 * gcc/clang compiling this port's own
					 * generated C is free to inline
					 * anything it likes regardless. */
	{"int",	Tint},
	{"intern",	Tintern},
	{"lint",	Tlint},
	{"long",	Tclong},	/* C integer-width modifier - see
					 * xtname's own port note in parl.y */
	{"nil",	Tnil},
	{"_Noreturn",	Tcqual},	/* C11 function specifier (real
					 * trigger: musl's own <stdlib.h>,
					 * `_Noreturn void abort(void);` and
					 * 3 others) - same accepted-and-
					 * ignored treatment as `inline`'s own
					 * note just above: this port never
					 * uses this for optimization or
					 * diagnostics either way, and the
					 * real gcc/clang compiling this
					 * port's own generated C sees its own
					 * `_Noreturn`/`noreturn` from the
					 * real system header regardless. */
	{"par",	Tpar},
	{"private",	Tprivate},
	{"proc",	Tprocess},
	{"raise",	Traise},
	{"__real__",	Trealpart},	/* GNU: real/imaginary part of a complex */
	{"__real",	Trealpart},
	{"__imag__",	Timagpart},
	{"__imag",	Timagpart},
	{"register",	Tcqual},	/* storage-class hint; ival 0 via tcqualival() */
	{"rescue",	Trescue},
	{"restrict",	Tcqual},	/* C99 pointer qualifier → Qrestrict */
	{"return",	Treturn},
	{"__signed__",	Tcsigned},	/* GNU spellings of signed (linux uapi headers) */
	{"__signed",	Tcsigned},
	{"signed",	Tcsigned},	/* see xtname's own port note in parl.y */
	{"sint",	Tsint},
	{"sizeof",	Tstorage},
	{"short",	Tcshort},	/* see xtname's own port note in parl.y */
	{"static",	Tintern},	/* C's `static` IS a real storage class,
					 * unlike `const`/`volatile`/`register`/
					 * `inline` just above (mere qualifiers,
					 * correctly Tcqual) - Alef's own
					 * `intern` keyword already means
					 * exactly this (file-only linkage,
					 * sclass's own `sclass Tintern { $$ =
					 * Internal; }`), so `static` reuses the
					 * SAME token rather than adding a
					 * redundant one. Used to be Tcqual too
					 * ("this port doesn't yet link multiple
					 * separately compiled units together at
					 * all, so that distinction is moot for
					 * now") - no longer true once alef-ld (the
					 * real linker, the current implementation's "Falta
					 * fazer" #1) existed to actually LINK
					 * more than one object file: a `static`
					 * global silently treated as ordinary
					 * (exported) linkage doesn't just lose
					 * an optimization the way an ignored
					 * `const`/`register` does - it produces
					 * a WRONG object file, one real alef-ld
					 * itself then correctly rejects as a
					 * genuine multiple-definition conflict
					 * the moment two separately compiled
					 * files each declare their own,
					 * unrelated `static` symbol of the same
					 * name (real Lua 5.4's own lopnames.h,
					 * `static const char *const opnames[]`,
					 * `#include`d verbatim by both lcode.c
					 * AND ltests.c - lua/liblua.a's own real
					 * trigger, caught by alef-ld itself refusing
					 * to link them, not silently producing
					 * a wrong binary). */
	{"struct",	Taggregate},	/* C synonym for `aggr` - see this
					 * port's own note on real-C-source
					 * support in main.c's port comment */
	{"switch",	Tswitch},
	{"task",	Ttask},
	{"typedef",	Tnewtype},
	{"typeof",	Ttypeof},
	{"uint",	Tuint},
	{"ulint",	Tluint},
	{"unalloc",	Tunalloc},
	{"union",	Tunion},
	{"unsigned",	Tcunsigned},	/* see xtname's own port note in parl.y */
	{"usint",	Tsuint},
	{"va_arg",	Tvaarg},	/* see term's own port note in parl.y,
					 * by OVASTART/OVAARG/OVAEND/OVACOPY */
	{"va_copy",	Tvacopy},
	{"va_end",	Tvaend},
	{"va_start",	Tvastart},
	/* musl's real <stdarg.h> expands the public va_* macros to these
	 * compiler-builtin spellings.  They have the identical semantics
	 * in both native code generation and C emission. */
	{"__builtin_va_copy",	Tvacopy},
	{"__builtin_va_end",	Tvaend},
	{"__builtin_va_start",	Tvastart},
	{"__builtin_va_arg",	Tvaarg},
	{"__builtin_offsetof",	Toffsetof},	/* offsetof(type, member-designator) */
	{"_Alignof",	Talignof},
	{"_Thread_local",	Tthread},	/* C11 storage class: parl.y sclass */
	{"__thread",	Tthread},	/* GNU spelling */
	{"_Alignas",	Talignas},	/* C11: parl.y sclass */	/* C11: sizeof-shaped, yields the alignment */
	{"__alignof__",	Talignof},
	{"__alignof",	Talignof},
	{"_Static_assert",	Tstaticassert},	/* C11 */
	{"_Generic",	Tgeneric},	/* C11 generic selection */
	{"void",	Tvoid},
	{"__volatile__",	Tcqual},	/* GNU spellings of volatile/inline */
	{"__volatile",	Tcqual},
	{"__asm__",	Tasm},	/* GNU extended asm: parl.y's `asmstmt` */
	{"__asm",	Tasm},
	{"volatile",	Tcqual},	/* → Qvolatile */
	{"while",	Twhile},
	{"tuple",	Ttuple},
	{"zerox",	Tzerox},
	{0,		0}
};

static char cmap[256];

void
kinit(void)
{
	int i;
	
	for(i = 0; keywds[i].name; i++) 
		enter(keywds[i].name, keywds[i].terminal);

	polyptr = enter("ptr", Tid);
	polysig = enter("sig", Tid);
	polysz = enter("siz", Tid);

	cmap['0'] = '\0'+1;
	cmap['n'] = '\n'+1;
	cmap['r'] = '\r'+1;
	cmap['t'] = '\t'+1;
	cmap['b'] = '\b'+1;
	cmap['f'] = '\f'+1;
	cmap['a'] = '\a'+1;
	cmap['v'] = '\v'+1;
	cmap['\\'] = '\\'+1;
	cmap['"'] = '"'+1;
}

static int
escchar(char c)
{
	int n, d;

	/* C hexadecimal escapes are part of the character escape itself,
	 * not ordinary text.  This matters to the native Lua build:
	 * LUA_SIGNATURE is written as "\x1bLua" and must begin with byte
	 * 0x1b, otherwise a source chunk beginning with 'x' is mistaken
	 * for a binary chunk by Lua's loader. */
	if(c == 'x' || c == 'X') {
		n = 0;
		for(d = 0; d < 2; d++) {
			c = Bgetc(bin);
			if(c >= '0' && c <= '9')
				n = (n << 4) | (c - '0');
			else if(c >= 'a' && c <= 'f')
				n = (n << 4) | (c - 'a' + 10);
			else if(c >= 'A' && c <= 'F')
				n = (n << 4) | (c - 'A' + 10);
			else {
				if(d == 0)
					fatal("malformed hexadecimal escape sequence");
				Bungetc(bin);
				break;
			}
		}
		return n;
	}

	/*
	 * Octal escapes: `\` + 1..3 digits from 0-7 (ISO C).  Always base 8 —
	 * `strtol(..., 0)` would treat `\100` as decimal 100 and break string
	 * literals like SQLite's `"\100\040\040"` page-header fractions.
	 */
	if(c >= '0' && c <= '7') {
		n = c - '0';
		for(d = 0; d < 2; d++) {
			c = Bgetc(bin);
			if(c < '0' || c > '7') {
				Bungetc(bin);
				break;
			}
			n = (n << 3) | (c - '0');
		}
		return n;
	}
	if(c >= '8' && c <= '9')
		fatal("octal escape digit out of range");

	n = cmap[(unsigned char)c];
	if(n == 0)
		return c;
	return n-1;
}

static void
polytab(char *text)
{
	char *p;
	Node *n, *i;

	p = text;
	while(*p && *p != ' ' && *p != '\t')
		p++;
	if(*p == '\0')
		goto bad;
	*p++ = '\0';
	while(*p && (*p == ' ' || *p == '\t'))
		p++;
	if(*p == '\0')
		goto bad;

	n = rtnode(text, nil, at(TIND, builtype[TFUNC]));
	i = rtnode(p, nil, builtype[TINT]);
	dynt(n, i);
	return;
bad:
	diag(0, "bad #pragma dynamic");
}

static void
pragma(char *buf)
{
	char *p, *e;

	p = buf;
	while(*p && *p != ' ' && *p != '\t')
		p++;
	if(*p == '\0')
		return;

	while(*p && (*p == ' ' || *p == '\t'))
		p++;
	if (*p == '\0')
		return;

	e = p;
	while(*e && *e != ' ' && *e != '\t')
		e++;

	if(*e == '\0')
		return;
	*e++ = '\0';

	if(strcmp(p, "lib") == 0) {
		p = strrchr(e, '"');
		if(p == 0)
			fatal("malformed #pragma");
		*p = '\0';
		p = strchr(e, '"')+1;
		linehist(strdup(p), -1);
	}
	else
	if(strcmp(p, "noprofile") == 0)
		txtprof = 1;	
	else
	if(strcmp(p, "profile") == 0)
		txtprof = 0;
	else
	if(strcmp(p, "dynamic") == 0)
		polytab(e);
}

/* Eat preprocessor directives */
static void
preprocessor(void)
{
	int i, c, off, push, pop;
	static char *basef;
	char buf[Strsize], *p, *q;

	SET(c);
	p = buf;
	for(i = sizeof(buf); i; i--) {
		c = Bgetc(bin);
		if(c == Eof)
			fatal("<eof> in preprocessor directive");

		if(c == '\n')
			break;
		*p++ = c;
	}
	if(c != '\n')
		fatal("malformed #");

	line++;
	*p = '\0';
	if(opt('p'))
		print("%s\n", buf);

	p = buf;
	while (*p == ' ' || *p == '\t')
		p++;

	if(strncmp(p, "line", 4) == 0) {
		p += 4;
		while (*p == ' ' || *p == '\t')
			 p++;
	}

	if(*p >= '0' && *p <= '9') {
		off = strtoul(p, &p, 10);
		while (*p == ' ' || *p == '\t')
			p++;
		if (*p == 0)
			fatal("malformed preprocessor statement");

		q = strrchr(p+1, '"');
		if (*p != '"' || q == 0)
			fatal("malformed #line");

		*q = '\0';
		/*
		 * Linemarker flags (GCC and clang): 1 = entering an included
		 * file, 2 = returning to the includer; 3 and 4 only describe
		 * the file. Without a flag the marker renames or renumbers the
		 * current file. Treating every marker as a new level made %L
		 * print cpp's synthetic preamble (<built-in>, <command-line>,
		 * stdc-predef.h) as an include chain in every diagnostic.
		 */
		push = pop = 0;
		for(q++; *q; ) {
			while(*q == ' ' || *q == '\t')
				q++;
			if(*q < '0' || *q > '9')
				break;
			i = strtoul(q, &q, 10);
			if(i == 1)
				push = 1;
			else if(i == 2)
				pop = 1;
		}
		p = strdup(p+1);
		if(basef == 0)
			basef = p;
		inbase = 0;
		if(strcmp(p, basef) == 0)
			inbase = 1;
		curfile = p;
		if(pop)
			linehist(0, 0);
		if(push)
			linehist(p, 0);
		/* linehist() takes offset 0 as a push: a line-0 marker
		 * (cpp's preamble) carries no source line to renumber. */
		if(off > 0)
			linehist(p, off);
		return;
	}
	if(strncmp(p, "pragma", 6) == 0)
		pragma(p+6);
}

String*
mkstring(char *fmt, ...)
{
	String *s;
	char buf[Strsize];
	va_list arg;

	va_start(arg, fmt);
	vseprint(buf, buf+sizeof(buf), fmt, arg);
	va_end(arg);
	/*
	 * Zeroed, not just `string`/`len`: everything else in a String -
	 * above all `wide`, which strnode() reads to decide the literal's
	 * ELEMENT TYPE (0 = char, otherwise wchar_t/char16_t) - used to be
	 * left holding whatever the allocator handed back. Every caller
	 * here synthesizes a plain narrow string (parl.y's `__func__`,
	 * type.c's own `check`/"fn()" strings), so a recycled chunk with a
	 * nonzero byte at that offset silently turned one into an L"..."
	 * and typed it `int*`: real sqlite3.c, whose amalgamation churns
	 * enough memory to start reusing chunks, then failed a handful of
	 * its thousands of asserts with "prototype mismatch: VOID
	 * __assert_fail(*BYTE, *BYTE, UINT, *BYTE) at arg 4 of type *INT"
	 * - the same assert() shape compiling fine everywhere else in the
	 * same file, which is exactly what an uninitialized read looks
	 * like from the outside.
	 */
	s = malloc(sizeof(String));
	if(s == nil)
		fatal("out of memory for a string constant");
	memset(s, 0, sizeof(String));
	s->string = strdup(buf);
	s->len = strlen(buf)+1;

	return s;
}

static int	widestr;	/* the string being read had an L prefix */
static int	attrpacked;	/* __attribute__((packed)) just scanned */
static long	attraligned;	/* __attribute__((aligned(N))) just scanned */
static void	applyattr(void);
int	pendalign;	/* aligned(N) for the next declarator (takealign()) */

static void
eatstring(void)
{
	String *s;
	char buf[Strsize];
	int esc, c, cnt;

	esc = 0;
	for(cnt = 0;;) {
		c = Bgetc(bin);
		switch(c) {
		case Eof:
			fatal("<eof> in string constant");

		case '\n':
			line++;
			diag(0, "newline in string constant");
			goto done;

		case '\\':
			if(esc) {
				buf[cnt++] = c;
				esc = 0;
				break;
			}
			esc = 1;
			break;

		case '"':
			if(esc == 0)
				goto done;

			/* fallthrough */
		default:
			if(esc) {
				c = escchar(c);
				esc = 0;
			}
			buf[cnt++] = c;
			break;
		}
	}
done:
	buf[cnt] = '\0';
	s = malloc(sizeof(String));
	/*
	 * `cnt+1` (the real byte count this loop itself already tracked,
	 * one for each character actually appended to `buf` - escchar()
	 * included, so a `\0` escape counts as exactly one real byte, not
	 * a terminator), not `strlen(buf)+1` - a real C string literal can
	 * legitimately contain an embedded NUL byte (`"\0"` mid-string,
	 * not just as the trailing terminator every literal already gets
	 * for free) - strlen() stops at the FIRST such byte regardless of
	 * where it falls, silently truncating this string's own tracked
	 * length (and therefore its later `sizeof()`/array-initializer
	 * byte count - decl.c's own string-initializer path reads `s->len`
	 * directly) to whatever came before it. A real, confirmed bug this
	 * session found the hard way: unmodified Lua 5.4's own lutf8lib.c,
	 * `#define UTF8PATT "[\0-\x7F\xC2-\xFD][\x80-\xBF]*"` (`\0` right
	 * after the opening bracket, deliberately - a valid Lua pattern
	 * character class covering byte value 0) - stored as `s->len=2`
	 * ("[" plus the real terminator) instead of the correct 15,
	 * silently truncating `utf8.charpattern` down to a single `[`
	 * with no closing `]` at all.
	 */
	s->len = cnt+1;
	s->wide = widestr;
	widestr = 0;
	/*
	 * `memcpy`, not `strdup(buf)` - strdup() ITSELF scans for the
	 * first NUL byte via its own internal strlen(), so it would
	 * silently truncate the copy at exactly the same embedded `\0`
	 * this function's own `->len` fix (just above) is guarding
	 * against, undoing that fix's whole point one line later.
	 */
	s->string = malloc(cnt+1);
	memcpy(s->string, buf, cnt+1);
	yylval.string = s;
}

/*
 * The only two GNU attributes this front end acts on (every other one
 * is still discarded, see the `__attribute__` note in rawlex()):
 * `weak` and `alias("name")` - the pair musl's `weak_alias(old, new)`
 * expands to. Recorded in gnuweak/gnualias and consumed by the very
 * next declaration to complete (aliasdecl()/fungen()/...); `abuf` is
 * the raw text of the balanced group after `__attribute__`.
 */
static int
attrword(char *p, char *word, int *len)
{
	int n, k;
	char *q;

	for(k = 0; k < 2; k++) {
		q = p;
		if(k == 1) {
			if(q[0] != '_' || q[1] != '_')
				continue;
			q += 2;
		}
		n = strlen(word);
		if(strncmp(q, word, n) != 0)
			continue;
		q += n;
		if(k == 1) {
			if(q[0] != '_' || q[1] != '_')
				continue;
			q += 2;
		}
		if(isalnum((uchar)*q) || *q == '_')
			continue;
		*len = q - p;
		return 1;
	}
	return 0;
}

static void
scanattr(char *b)
{
	char *p, *e;
	int n;

	for(p = b; *p;) {
		if(!isalpha((uchar)*p) && *p != '_') {
			p++;
			continue;
		}
		if(attrword(p, "weak", &n)) {
			gnuweak = 1;
			p += n;
			continue;
		}
		if(attrword(p, "naked", &n)) {
			/* no prologue or epilogue: the body is asm (Declnaked) */
			declctor |= Declnaked;
			p += n;
			continue;
		}
		if(attrword(p, "regparm", &n)) {
			/* regparm(N): the first N arguments in registers, where
			 * the target has such a convention (Declregparm) */
			long r;

			p += n;
			while(*p == ' ' || *p == '\t')
				p++;
			r = *p == '(' ? strtol(p + 1, nil, 0) : 0;
			if(r >= 1 && r <= 3)
				declctor = (declctor & ~(3 * Declregparm)) | (int)r * Declregparm;
			continue;
		}
		if(attrword(p, "constructor", &n) || attrword(p, "destructor", &n)) {
			/* a priority, `constructor(101)`, is accepted and
			 * ignored: one init array, in link order */
			declctor |= (p[0] == '_' ? p[2] : p[0]) == 'c' ? Declctor : Decldtor;
			p += n;
			continue;
		}
		if(attrword(p, "visibility", &n)) {
			/* visibility("default"|"hidden"|"protected"|"internal") */
			p += n;
			while(*p && *p != '"' && *p != ')')
				p++;
			if(*p == '"') {
				p++;
				if(strncmp(p, "default\"", 8) == 0)
					declvis = 1;
				else if(strncmp(p, "hidden\"", 7) == 0 || strncmp(p, "internal\"", 9) == 0)
					declvis = 2;
				else if(strncmp(p, "protected\"", 10) == 0)
					declvis = 3;
				while(*p && *p != '"')
					p++;
				if(*p == '"')
					p++;
			}
			continue;
		}
		if(attrword(p, "packed", &n)) {
			attrpacked = 1;
			p += n;
			continue;
		}
		if(attrword(p, "aligned", &n)) {
			long a;

			p += n;
			while(*p == ' ' || *p == '\t')
				p++;
			a = 16;		/* GCC: bare `aligned` = the largest useful alignment */
			if(*p == '(')
				a = strtol(p + 1, nil, 0);
			if(a > 0 && (a & (a - 1)) == 0 && a > attraligned)
				attraligned = a;
			continue;
		}
		if(attrword(p, "alias", &n)) {
			p += n;
			while(*p && *p != '"' && *p != ')')
				p++;
			if(*p == '"') {
				p++;
				e = strchr(p, '"');
				if(e != nil && e - p < (int)sizeof gnualias) {
					memmove(gnualias, p, e - p);
					gnualias[e - p] = 0;
					p = e + 1;
				}
			}
			continue;
		}
		while(isalnum((uchar)*p) || *p == '_')
			p++;
	}
}

/*
 * A `long double` literal (`1.5L`, `0x1.62e42fefa39ef35793c7673007e6p-1L`)
 * keeps its exact x87 extended value: yylval.fval is a double, too narrow,
 * so the value goes into ldconsts[] and Tlfconst carries the INDEX (parl.y
 * turns it back into a constant node). The text is converted by the host's
 * strtold when that is itself an x87 long double (which the compiler is
 * built with, and, self-hosted, compiles to); any other host falls back to
 * the double-rounded value.
 */
extern long double strtold(const char*, char**);

static int
ldconst(char *text, double dv)
{
	Ldconst *c;

	if((nldconsts & 63) == 0)
		ldconsts = realloc(ldconsts, (nldconsts + 64) * sizeof(Ldconst));
	c = &ldconsts[nldconsts];
	c->d = dv;
	if(sizeof(long double) == 16 && LDBL_MANT_DIG_ == 64) {
		long double v;

		{
			char buf[512];
			int k;

			strncpy(buf, text, sizeof buf - 1);
			buf[sizeof buf - 1] = 0;
			for(k = strlen(buf); k > 0 && (buf[k-1] == 'l' || buf[k-1] == 'L'); k--)
				buf[k-1] = 0;
			v = strtold(buf, nil);
		}
		memset(c->ext, 0, sizeof c->ext);
		memmove(c->ext, &v, 10);
		c->d = (double)v;
	} else
		dbl2ext(dv, c->ext);
	return nldconsts++;
}

static int	rawprev;	/* last token rawlex() returned - see numsym()'s tag lookup */
static int	rawlex_(void);

static int
rawlex(void)
{
	rawprev = rawlex_();
	yylval.srcline = toklinepos;
	yylval.srccol = tokcolpos;
	return rawprev;
}

static int
rawlex_(void)
{
	int c, last;
	static int pendingdot;	/* `..` not followed by a third dot */

	if(pendingdot) {
		pendingdot = 0;
		return '.';
	}
	c = '\n';

loop:
	last = c;
	c = Bgetc(bin);
	toklinepos = line;
	tokcolpos = ncurl;
	switch(c) {
	case Eof:
		linehist(0, 0);
		return Eof;

	case '"':
		eatstring();
		return Tstring;

	case '#':
		if(last == '\n') {
			preprocessor();
			c = '\n';
		}
		goto loop;

	case ' ':
	case '\t':
		goto loop;

	case '\n':
		if(opt('L'))
			print("%L\n", line);
		line++;
		goto loop;

	case '.':
		c = Bgetc(bin);
		if(c == '.') {
			/* `...` is one token (C's ellipsis; GNU `case a ... b`) */
			c = Bgetc(bin);
			if(c == '.')
				return Tellipsis;
			Bungetc(bin);
			pendingdot = 1;
			return '.';
		}
		Bungetc(bin);
		if(isdigit(c))
			return numsym('.');
		return '.';

 	case ':':
		c = Bgetc(bin);
		if(c == ':')
			return Titer;
		if(c == '=')
			return Tvasgn;
		Bungetc(bin);
		return ':';

	case '(':
		/* GNU `({ ... })`: one token in C, where `({` means nothing else */
		if(cmode) {
			c = Bgetc(bin);
			while(c == ' ' || c == '\t')
				c = Bgetc(bin);
			if(c == '{')
				return Tsexpr;
			Bungetc(bin);
		}
		return '(';
	case ')':
	case '[':
	case ']':
	case ';':
	case ',':
	case '~':
	case '?':
	case '}':
	case '{':
	case '$':
		return c;

	case '+':
		c = Bgetc(bin);
		if(c == '=')
			return Taddeq;
		if(c == '+')
			return Tinc;
		Bungetc(bin);
		return '+';

	case '/':
		c = Bgetc(bin);
		if(c == '=')
			return Tdiveq;
		Bungetc(bin);
		return '/';

	case '%':
		c = Bgetc(bin);
		if(c == '=')
			return Tmodeq;
		Bungetc(bin);
		return '%';

	case '^':
		c = Bgetc(bin);
		if(c == '=')
			return Txoreq;
		Bungetc(bin);
		return '^';

	case '*':
		c = Bgetc(bin);
		if(c == '=')
			return Tmuleq;
		Bungetc(bin);
		return '*';

	case '\'':
		c = Bgetrune(bin);
		if(c == '\\')
			yylval.ival = escchar(Bgetc(bin));
		else
			yylval.ival = c;
		c = Bgetc(bin);
		if(c != '\'') {
			diag(0, "missing '");
			Bungetc(bin);
		}
		return Tconst;

	case '&':
		c = Bgetc(bin);
		if(c == '&')
			return Tandand;
		if(c == '=')
			return Tandeq;
		Bungetc(bin);
		return '&';

	case '=':
		c = Bgetc(bin);
		if(c == '=')
			return Teq;
		Bungetc(bin);
		return '=';

	case '|':
		c = Bgetc(bin);
		if(c == '|')
			return Toror;
		if(c == '=')
			return Toreq;
		Bungetc(bin);
		return '|';

	case '<':
		c = Bgetc(bin);
		if(c == '=')
			return Tleq;
		if(c == '<') {
			c = Bgetc(bin);
			if(c == '=')
				return Tlsheq;
			Bungetc(bin);
			return Tlsh;
		}
		if(c == '-') {
			/*
			 * Alef channel receive `<-x`. In C mode this must be
			 * relational `<` followed by unary/negative `-`
			 * (e.g. `Y<-4713`).
			 */
			if(cmode) {
				Bungetc(bin);
				return '<';
			}
			return Tcomm;
		}
		Bungetc(bin);
		return '<';

	case '>':
		c = Bgetc(bin);
		if(c == '=')
			return Tgeq;
		if(c == '>') {
			c = Bgetc(bin);
			if(c == '=')
				return Trsheq;
			Bungetc(bin);
			return Trsh;
		}
		Bungetc(bin);
		return '>';

	case '!':
		c = Bgetc(bin);
		if(c == '=')
			return Tneq;
		if(c == '{')
			return Tguard;
		Bungetc(bin);
		return '!';

	case '-':
		c = Bgetc(bin);
		if(c == '>')
			return Tindir;
		if(c == '=')
			return Tsubeq;
		if(c == '-')
			return Tdec;
		Bungetc(bin);
		return '-';

	default:
		return numsym(c);
	}
}

/*
 * nextistid(): see numsym()'s own use of this, right where it
 * resolves an identifier's Sym into a token. C's tag and ordinary-
 * identifier namespaces are separate; Alef's own symbol table has
 * one, unified namespace instead. `typedef union Tag { members }
 * Alias;`, when Alias happens to be spelled exactly like Tag (real
 * C's everyday `typedef union Value {...} Value;`, lobject.h - the
 * ONLY reason this function exists), would otherwise have the alias
 * occurrence resolve as Ttypename too (same Sym*, marked as a type by
 * the tag's own declaration moments earlier) - and no vardecl
 * alternative accepts that (adding one reopens, one token earlier,
 * the exact shift/reduce ambiguity ztname's own new with-body
 * alternative - see parl.y - already had to solve for the tag
 * itself). This lets parl.y's semantic action mark "the very next
 * resolution of this exact symbol is the alias, not a type
 * reference" - a one-shot exception, consumed the moment it fires,
 * so it can never misfire on some later, unrelated appearance of the
 * same name.
 */
static Sym *nextid;

void
nextistid(Sym *s)
{
	if(cmode)
		return;	/* tags and ordinary names are distinct Syms in C */
	nextid = s;
}

/*
 * armtag()/tagarmed/tagsym: see yylex()'s own wrapper (below) for
 * where this is consumed. Real C's `union { members } name;` (an
 * anonymous - or tagged - aggr/union given a genuine FIELD name right
 * after its own body, lobject.h's own `TString`: `union { size_t
 * lnglen; TString *hnext; } u;`) collides with Alef's own, much
 * older idiom of OPTIONALLY repeating the tag after the closing `}`
 * (`typespec`'s own trailing `ztag` - `struct Foo {...} Foo;`, purely
 * cosmetic even in the original grammar - see buildtype()'s own
 * handling: a matching repeat only ever sets `t->tag` to the exact
 * same symbol it would already default to): both are a bare
 * `Tid ';'` right there, indistinguishable to LALR(1) with no
 * information beyond the token itself (tried teaching `decl` a new
 * `typespec vardecllist ';'` alternative directly against `typespec`
 * as it stood - 3 new shift/reduce conflicts, all on this exact
 * `Tid`).
 *
 * Resolved by removing the ambiguity at its root instead of trying to
 * out-precedence it: `typespec`'s own Taggregate/Tunion alternatives
 * (parl.y) no longer have a trailing `ztag` grammar slot at all, so
 * there is nothing left there for a following `Tid` to conflict
 * with - `decl`'s own new `typespec vardecllist ';'` alternative is
 * free to claim it as an ordinary field-declarator start. armtag()
 * (called from a mid-rule action right after that same `'}'`, the
 * same timing nextistid() already relies on - the parser reduces an
 * unconditional epsilon there before it ever asks the lexer for the
 * next real lookahead) tells the lexer which symbol, if any, was the
 * tag just closed; the very next identifier the lexer resolves is
 * checked once, one-shot, against it - a match silently discards
 * that one token (the old repeat-tag idiom, now purely a no-op
 * skipped like whitespace, its only real effect already redundant
 * per buildtype()'s own note above) and re-lexes the token after it,
 * while anything else (a different spelling, or no tag was open at
 * all) is left completely alone, flowing into `decl`'s new
 * alternative exactly like any other field name would.
 */
static int tagarmed;
static Sym *tagsym;

void
armtag(Sym *s)
{
	if(cmode)
		return;
	tagarmed = 1;
	tagsym = s;
}

/*
 * Map a Tcqual keyword spelling to Type.qual bits. Function/storage
 * hints (`inline`, `register`, `_Noreturn`) return 0 and stay ignored.
 */
static ulong
tcqualival(char *name)
{
	if(strcmp(name, "const") == 0 || strcmp(name, "__const") == 0 ||
	   strcmp(name, "__const__") == 0)
		return Qconst;
	if(strcmp(name, "volatile") == 0 || strcmp(name, "__volatile") == 0 ||
	   strcmp(name, "__volatile__") == 0)
		return Qvolatile;
	if(strcmp(name, "restrict") == 0 || strcmp(name, "__restrict") == 0 ||
	   strcmp(name, "__restrict__") == 0)
		return Qrestrict;
	if(strcmp(name, "_Atomic") == 0)
		return Qatomic;
	return 0;
}

/*
 * GCC's library builtins: `__builtin_memcpy` and the like mean the C
 * library function of that name, which the program declares (a
 * freestanding one provides memcpy, memmove, memset and memcmp itself).
 */
static char*
libbuiltin(char *name)
{
	static char *lib[] = {
		"memcpy", "memmove", "memset", "memcmp", "memchr",
		"strlen", "strcmp", "strncmp", "strcpy", "strncpy", "strcat",
		"strncat", "strchr", "strrchr", "abs", "labs", "llabs", nil
	};
	int i;

	if(!cmode || strncmp(name, "__builtin_", 10) != 0)
		return name;
	for(i = 0; lib[i] != nil; i++)
		if(strcmp(name + 10, lib[i]) == 0)
			return lib[i];
	return name;
}

int
numsym(char first)
{
	int c;
	char *p;
	int single, ldbl, imag;
	char lfsym[512];
	Sym *s;
	Type *t;
	enum { Int, Hex, Frac, Expsign, Exp, Suffix, Fsuffix,
		Hexfrac, Hexexpsign, Hexexp, Hexfsuffix, Bin } state;
	int binary;	/* a `0b` literal (GNU C, C23) */

	symbol[0] = first;
	p = symbol;
	single = 0;
	ldbl = 0;

	if(first == '.')
		state = Frac;
	else
		state = Int;
	binary = 0;

	if(isdigit(*p++) || state == Frac) {
		for(;;) {
			c = Bgetc(bin);
			if(c < 0)
				fatal("<eof> eating numeric");

			/* no newline belongs to a number: the one that ends it
			 * goes back (Bungetc at `done:`) and is counted there */
			switch(state) {
			case Int:
				if(strchr("01234567890", c))
					break;
				switch(c) {
				case 'x':
				case 'X':
					state = Hex;
					break;
				/* `0b1010` (GNU C, C23): only right after a lone 0 */
				case 'b':
				case 'B':
					if(p != symbol + 1 || symbol[0] != '0')
						goto done;
					state = Bin;
					binary = 1;
					break;
				case '.':
					state = Frac;
					break;
				case 'e':
				case 'E':
					state = Expsign;
					break;
				/*
				 * C's integer-literal suffixes (`u`/`U`/`l`/
				 * `L`, in any combination/order -
				 * `4000000000u`, `1LL`, `0xffffffffUL`, ...)
				 * - Alef itself never had these (yylval.ival
				 * is already just a plain integer regardless
				 * of suffix, so there is no separate meaning
				 * to preserve, only characters to consume
				 * instead of leaving them to lex as a bogus
				 * next token). Hit compiling real C source
				 * through this port for the first time - see
				 * the current implementation's "C: compatibilidade" section.
				 */
				case 'u':
				case 'U':
				case 'l':
				case 'L':
					state = Suffix;
					break;
				default:
					goto done;
				}
				break;
			case Bin:
				if(c == '0' || c == '1')
					break;
				switch(c) {
				case 'u':
				case 'U':
				case 'l':
				case 'L':
					state = Suffix;
					break;
				default:
					goto done;
				}
				break;
			case Hex:
				if(strchr("01234567890abcdefABCDEF", c))
					break;
				switch(c) {
				case 'u':
				case 'U':
				case 'l':
				case 'L':
					state = Suffix;
					break;
				/*
				 * C99 hex float (`0x1.8p3`, `0x.4p-2`) -
				 * the `p`/`P` exponent marker is mandatory
				 * here (unlike decimal's optional `e`/`E`):
				 * a hex mantissa alone is ambiguous between
				 * "this is a hex integer, stop" and "this
				 * is the start of a hex float", and real C
				 * resolves it by requiring the exponent
				 * always be spelled out. See Hexfrac/
				 * Hexexpsign/Hexexp below, and their own
				 * dispatch at `done:` - real strtod()
				 * handles the actual hex-to-double
				 * conversion (mpatof(), used for decimal
				 * floats just below, has no hex support of
				 * its own, and duplicating strtod()'s own
				 * correctly-rounded hex-mantissa math here
				 * would be a real reimplementation, not a
				 * small addition).
				 */
				case '.':
					state = Hexfrac;
					break;
				case 'p':
				case 'P':
					state = Hexexpsign;
					break;
				default:
					goto done;
				}
				break;
			case Suffix:
				if(strchr("uUlL", c) == 0)
					goto done;
				break;
			/*
			 * Float suffix (`f`/`F`/`l`/`L` - `1.5f`, `1.5L`,
			 * `0x1p4f`): a SEPARATE state from the integer
			 * Suffix just above (not merely reusing it), even
			 * though the accepted characters overlap for `l`/
			 * `L` - the `done:` dispatch switch below needs to
			 * tell a plain integer with a `u`/`l` suffix apart
			 * from a float with an `f`/`l` suffix (Tconst vs
			 * Tfconst), and state is the only signal it has.
			 */
			case Fsuffix:
				if(strchr("fFlL", c) == 0)
					goto done;
				break;
			case Frac:
				if(strchr("01234567890", c))
					break;
				if(c == 'e' || c == 'E')
					state = Expsign;
				else if(strchr("fFlL", c))
					state = Fsuffix;
				else
					goto done;
				break;
			case Expsign:
				state = Exp;
				if(c == '-' || c == '+')
					break;
				/* else fall through */
			case Exp:
				if(strchr("01234567890", c))
					break;
				if(strchr("fFlL", c))
					state = Fsuffix;
				else
					goto done;
				break;
			case Hexfrac:
				if(strchr("01234567890abcdefABCDEF", c))
					break;
				if(c == 'p' || c == 'P')
					state = Hexexpsign;
				else
					goto done;
				break;
			case Hexexpsign:
				state = Hexexp;
				if(c == '-' || c == '+')
					break;
				/* else fall through */
			case Hexexp:
				/* decimal digits even here - C99's own hex
				 * float exponent is always base 10 (it's a
				 * power of 2, not 16 - `0x1p4` is 1*2^4, not
				 * 1*16^4), never hex digits. */
				if(strchr("01234567890", c))
					break;
				if(strchr("fFlL", c))
					state = Hexfsuffix;
				else
					goto done;
				break;
			case Hexfsuffix:
				if(strchr("fFlL", c) == 0)
					goto done;
				break;
			}
			*p++ = c;
		}
	done:
		/*
		 * GNU/C99 imaginary suffix (`1.0i`, `1.0fi`, `2i`): musl's
		 * <complex.h> spells `I` as `(0.0f+1.0fi)`. Consumed here and
		 * reported as its own token (T*ifconst) so the parser builds
		 * `(_Complex T){0, v}`.
		 */
		imag = cmode && (c == 'i' || c == 'j' || c == 'I' || c == 'J') &&
			state != Hex && state != Suffix && state != Expsign &&
			state != Hexfrac && state != Hexexpsign;
		if(imag) {
			if(state == Int)
				state = Frac;	/* `2i`: a double imaginary */
			/* glibc spells it `1.0iF`: the width suffix may follow */
			c = Bgetc(bin);
			if(state != Fsuffix && state != Hexfsuffix &&
			   (c == 'f' || c == 'F' || c == 'l' || c == 'L')) {
				single = c == 'f' || c == 'F';
				ldbl = !single;
				*p = '\0';
				strncpy(lfsym, symbol, sizeof lfsym - 1);
				lfsym[sizeof lfsym - 1] = 0;
			} else
				Bungetc(bin);
		} else
			Bungetc(bin);
		*p = '\0';
		switch(state) {
		default:
			/*
			 * globl.h's own note on constdecimal: a leading '0'
			 * means either a hex literal (state == Hex, already
			 * consumed the 'x'/'X' - symbol itself still starts
			 * '0') or an octal one (no separate lexer state for
			 * that - this port's own Int state covers both plain
			 * decimal and leading-zero octal alike, exactly like
			 * strtoul(..., 0)'s own base-0 auto-detection just
			 * below already relies on).
			 */
			constdecimal = symbol[0] != '0';
			{
				char *end;

				if(binary)
					yylval.ival = strtoul(symbol + 2, &end, 2);
				else
					yylval.ival = strtoul(symbol, &end, 0);
				/* only integer suffixes may follow: `08`/`0778` used
				 * to lose their 8s without a word */
				if(*end != '\0' && strspn(end, "uUlL") != strlen(end))
					diag(ZeroN, "invalid digit '%c' in constant %s", *end, symbol);
			}
			/* C99 6.4.4.1: the literal's type depends on its u/l suffixes */
			constflags = 0;
			{
				char *q;

				for(q = symbol; *q; q++)
					if(*q == 'u' || *q == 'U')
						constflags |= 1;
					else if(*q == 'l' || *q == 'L')
						constflags |= (constflags & 2) ? 4 : 2;	/* l, then ll */
			}
			return Tconst;
		case Fsuffix:
			/*
			 * mpatof() (just below, and its own file header)
			 * parses strict decimal float syntax only - any
			 * trailing suffix character (`f`/`F`/`l`/`L`,
			 * meaningless for VALUE purposes: this port's own
			 * Tfconst is always a plain double regardless)
			 * fails it outright, so it never sees one.
			 */
			single = cmode && p > symbol && (p[-1] == 'f' || p[-1] == 'F');
			ldbl = cmode && p > symbol && (p[-1] == 'l' || p[-1] == 'L');
			strncpy(lfsym, symbol, sizeof lfsym - 1);
			lfsym[sizeof lfsym - 1] = 0;
			while(p > symbol && strchr("fFlL", p[-1]))
				*--p = '\0';
			/* fallthrough */
		case Frac:
		case Expsign:
		case Exp:
			/*
			 * strtod, not mpatof(): mpatof() truncates instead of rounding to
			 * nearest, so e.g. `1.57079632679597125389e+00` came out one ulp
			 * low - every libm coefficient in real C source was affected.
			 */
			yylval.fval = strtod(symbol, nil);
			if(single) {
				yylval.fval = strtof(symbol, nil);
				return imag ? Tsifconst : Tsfconst;
			}
			if(ldbl){
				yylval.fval = ldconst(lfsym, yylval.fval);
				return imag ? Tlifconst : Tlfconst;
			}
			return imag ? Tifconst : Tfconst;
		case Hexfsuffix:
			single = cmode && p > symbol && (p[-1] == 'f' || p[-1] == 'F');
			ldbl = cmode && p > symbol && (p[-1] == 'l' || p[-1] == 'L');
			strncpy(lfsym, symbol, sizeof lfsym - 1);
			lfsym[sizeof lfsym - 1] = 0;
			while(p > symbol && strchr("fFlL", p[-1]))
				*--p = '\0';
			/* fallthrough */
		case Hexfrac:
		case Hexexpsign:
		case Hexexp:
			yylval.fval = strtod(symbol, nil);	/* C99 hex float, correctly rounded */
			if(single) {
				yylval.fval = strtof(symbol, nil);
				return imag ? Tsifconst : Tsfconst;
			}
			if(ldbl){
				yylval.fval = ldconst(lfsym, yylval.fval);
				return imag ? Tlifconst : Tlfconst;
			}
			return imag ? Tifconst : Tfconst;
		}

	}

	for(;;) {
		c = Bgetc(bin);
		if(c < 0)
			fatal("<eof> eating symbols");
		if(c != '_')
		if(!isalnum(c)) {
			Bungetc(bin);
			break;
		}
		*p++ = c;
	}

	*p = '\0';

	/*
	 * C's wide-character/wide-string literals (`L'\0'`, `L"..."`) -
	 * vix/'s own real trigger (a large, unmodified real C editor):
	 * `wc != L'\0'` (main.c, text-util.c), comparing an already-read
	 * `wchar_t` against a wide NUL. The `L` prefix has already been
	 * lexed as an ordinary one-character identifier by the loop just
	 * above by the time control reaches here; if it's immediately
	 * (no space) followed by `'`/`"`, this was never really an
	 * identifier - re-dispatch through rawlex() to lex the `'.../".."`
	 * that follows as the real Tconst/Tstring token instead, silently
	 * dropping the `L` (this port's Tconst is already a plain int
	 * value and Tstring a plain byte string regardless of any real
	 * "wide" encoding - the only thing real C source here ever reads
	 * back out of one is the numeric/byte content, never the width),
	 * same "skip it like whitespace, at the raw character level"
	 * approach as `__attribute__`/`__extension__` just below.
	 */
	/* C11 adds u8"" (plain UTF-8), u"" (char16_t) and U"" (char32_t,
	 * the same 4-byte elements as L"") - and u'x' / U'x' constants */
	if(cmode && (strcmp(symbol, "L") == 0 || strcmp(symbol, "U") == 0 ||
	   strcmp(symbol, "u") == 0 || strcmp(symbol, "u8") == 0)) {
		c = Bgetc(bin);
		if((c == '\'' && symbol[1] != '8') || c == '"') {
			if(c == '"')
				widestr = symbol[0] == 'u' ? (symbol[1] == '8' ? 0 : 2) : 1;
			Bungetc(bin);
			return rawlex();
		}
		Bungetc(bin);
	}

	/*
	 * GCC's `__attribute__((...))` and `__extension__` - not C at
	 * all (compiler-specific decoration: linkage visibility, warning
	 * suppression, alignment, ...), but pervasive in real-world
	 * headers (llimits.h's own LUAI_FUNC, hit compiling real C
	 * source through this port for the first time - see
	 * the current implementation's "C: compatibilidade" section). No grammar
	 * addition parses arbitrary attribute-list syntax sanely (it's
	 * not one fixed shape - `noreturn`, `visibility("x")`,
	 * `aligned(16)`, ...); skipped here instead, at the raw character
	 * level, exactly as if it - and, for `__attribute__`, the
	 * balanced-paren group right after it - were whitespace. Safe to
	 * discard for correctness (not performance/ABI fidelity): this
	 * port's own codegen already makes its own choices for exactly
	 * what these attributes tune (linkage, warnings), so there is
	 * nothing here for them to override either way.
	 */
	if(strcmp(symbol, "__attribute__") == 0 || strcmp(symbol, "__extension__") == 0) {
		int depth;

		if(strcmp(symbol, "__attribute__") == 0) {
			char abuf[512];
			int alen;

			alen = 0;
			do
				c = Bgetc(bin);
			while(c == ' ' || c == '\t' || c == '\n');
			if(c == '(') {
				for(depth = 1; depth > 0;) {
					c = Bgetc(bin);
					if(c < 0)
						fatal("<eof> eating __attribute__");
					if(c == '(')
						depth++;
					else if(c == ')')
						depth--;
					if(alen < (int)sizeof abuf - 1)
						abuf[alen++] = c;
				}
				abuf[alen] = 0;
				scanattr(abuf);
				applyattr();
			} else
				Bungetc(bin);
		}
		return rawlex();
	}

	/*
	 * C keeps struct/union/enum tags in their own namespace: the
	 * identifier right after `struct`/`union`/`enum` names a tag,
	 * everything else an ordinary identifier (see entertag()).
	 */
	if(cmode && (rawprev == Taggregate || rawprev == Tunion || rawprev == Tset))
		s = entertag(symbol);
	else
		s = enter(libbuiltin(symbol), Tid);

	/*
	 * One-shot exception: see nextistid()'s own header comment
	 * (below) for why this exists - real C's `typedef union Value
	 * {...} Value;` idiom, the tag and the alias sharing one
	 * spelling, needs the very next resolution of THIS symbol to
	 * lex as a plain Tid even though its lexval says Ttypename now.
	 */
	if(s == nextid) {
		nextid = nil;
		yylval.sym = s;
		return Tid;
	}

	/*
	 * Language standard (-std=): a strict ISO mode below the standard
	 * that introduced a keyword does not have it (`inline`/`restrict`
	 * are ordinary identifiers in C89) or refuses it (C11 spellings
	 * under C89/C99), instead of silently accepting the newest dialect.
	 */
	if(cmode && cstrict && s->lexval == Tcqual && cver < 1999 &&
	   (strcmp(s->name, "inline") == 0 || strcmp(s->name, "restrict") == 0)) {
		yylval.sym = s;
		return Tid;
	}
	if(cmode && cver >= 2023 && s->lexval == Tid && strcmp(s->name, "static_assert") == 0)
		s->lexval = Tstaticassert;	/* a keyword since C23 */
	if(cmode && cstrict && cver < 2011 &&
	   (s->lexval == Tgeneric || s->lexval == Tstaticassert ||
	    (s->lexval == Talignof && strcmp(s->name, "_Alignof") == 0) ||
	    (s->lexval == Tcqual && strcmp(s->name, "_Noreturn") == 0)))
		diag(nil, "%s requires -std=c11 or later (or a gnuNN mode)", s->name);

	/*
	 * In a `.c` source none of Alef's own statement/type keywords exist,
	 * and C code freely uses those spellings as identifiers (musl's
	 * `size_t *alt`, `char proc[...]`, `struct task`, ...).
	 */
	if(cmode) {
		switch(s->lexval) {
		case Tselect:	/* alt */
		case Tprocess:	/* proc */
		case Ttask:
		case Tpar:
		case Tbecome:
		case Trescue:
		case Talloc:
		case Tunalloc:
		case Tzerox:
		case Ttuple:
		case Tchannel:
		case Tprivate:
		case Tcheck:	/* zlib's `unsigned long check;` member */
			yylval.sym = s;
			return Tid;
		}
	}

	/*
	 * C scoped ordinary bindings: a local that shadows a typedef, or a
	 * parameter bound early, must lex as Tid even when the immortal
	 * Sym still carries sticky Ttypename.
	 */
	if(cmode && csymtab &&
	   (s->lexval == Tid || s->lexval == Ttypename) &&
	   !(rawprev == Taggregate || rawprev == Tunion || rawprev == Tset)) {
		Symbind *b;

		b = symtab_lookup(csymtab, s->name, NsOrdinary);
		if(b != nil) {
			if(b->kind == BkObject) {
				yylval.sym = s;
				return Tid;
			}
			if(b->kind == BkTypedef) {
				if(s->ltype == nil && b->decl != nil)
					s->ltype = (Type*)b->decl;
				/* fall through to Ttypename below */
				s->lexval = Ttypename;
			}
		}
	}

	switch(s->lexval) {
	case Tid:
		yylval.sym = s;
		break;

	case Tsname:
		yylval.ival = s->sval;
		break;

	case Ttypename:
		t = abt(TXXX);
		if(s->ltype)
			*t = *(s->ltype);
		else
			t->sym = s;

		yylval.ltype.t = t;
		yylval.ltype.s = s;
		break;

	/*
	 * Every OTHER keyword too (Tcheck included) - not read by any of
	 * this switch's own token-specific cases above, but yylex()'s own
	 * `Ttypename check`-vs-declarator disambiguation (its own note,
	 * right after the `?`/ternary one) needs the actual Sym back to
	 * re-tag a keyword hit as a plain Tid when context proves that's
	 * what it really is - harmless for every keyword that never gets
	 * re-tagged this way, since nothing else ever reads yylval.sym for
	 * those.
	 */
	default:
		yylval.sym = s;
		break;
	}
	/*
	 * C mode (a `.c` source): `float` is IEEE single (TSFLOAT), `double`
	 * stays the 8-byte TFLOAT. A `.l` (Alef) source keeps Alef's own
	 * meaning - `float` IS the 64-bit type there.
	 */
	if(cmode && s->lexval == Tfloat && strcmp(s->name, "float") == 0)
		return Tsfloat;
	if(s->lexval == Tcqual && cmode && (strcmp(s->name, "inline") == 0 ||
	   strcmp(s->name, "__inline") == 0 || strcmp(s->name, "__inline__") == 0))
		declinline = 1;	/* for the function this declares (fundecl) */
	if(s->lexval == Tcqual)
		yylval.ival = tcqualival(s->name);
	if(s->lexval == Tasm && strcmp(s->name, "__asm") == 0 && asmblock())
		return Tasmblock;
	return s->lexval;
}

/*
 * `__asm` at the end of its line opens a block of assembly text, up to
 * `__endasm` (and its `;`): the SDCC spelling of basic asm, the text as
 * it is after the preprocessor (macros expanded, comments gone). Any
 * other `__asm` is GNU asm (`__asm (...)`, `__asm volatile (...)`).
 */
static int
asmblock(void)
{
	String *s;
	char *buf;
	int c, n, cap, last;
	static const char end[] = "__endasm";

	do
		c = Bgetc(bin);
	while(c == ' ' || c == '\t' || c == '\r');
	if(c != '\n') {
		Bungetc(bin);
		return 0;
	}
	line++;
	cap = 256;
	buf = malloc(cap);
	n = 0;
	last = '\n';
	for(;;) {
		c = Bgetc(bin);
		if(c == Eof)
			fatal("<eof> in __asm block: no __endasm");
		if(c == '#' && last == '\n') {
			/* a line marker of the preprocessor */
			preprocessor();
			last = '\n';
			continue;
		}
		if(c == '\n')
			line++;
		if(n + 2 >= cap)
			buf = realloc(buf, cap *= 2);
		buf[n++] = c;
		last = c;
		if(n >= (int)sizeof end - 1 && memcmp(buf + n - (sizeof end - 1), end, sizeof end - 1) == 0 &&
		   (n == (int)sizeof end - 1 || !(isalnum((unsigned char)buf[n - sizeof end]) || buf[n - sizeof end] == '_'))) {
			c = Bgetc(bin);
			if(isalnum(c) || c == '_') {
				Bungetc(bin);
				continue;
			}
			Bungetc(bin);
			n -= sizeof end - 1;
			break;
		}
	}
	/* the `;` after __endasm */
	do
		c = Bgetc(bin);
	while(c == ' ' || c == '\t' || c == '\r');
	if(c != ';')
		Bungetc(bin);
	buf[n] = '\0';
	s = malloc(sizeof(String));
	s->len = n + 1;
	s->wide = 0;
	s->string = buf;
	yylval.string = s;
	return 1;
}

/*
 * yylex(): wraps rawlex() (the real scanner, above) with the lexer
 * feedback `struct Tag`/`union Tag` needs to work as a plain
 * REFERENCE to an already-declared aggr/union (`struct Foo x;` after
 * an earlier `struct Foo {...};` - real C's everyday pattern) without
 * colliding with typespec's existing `Taggregate ztag '{' ...`
 * production, which always defines/redefines one. This session tried
 * teaching the *parser* that distinction first (a new xtname
 * alternative reusing Taggregate/Tunion) and reverted it: with one
 * token of lookahead, LALR(1) genuinely cannot tell "defining" from
 * "referencing" apart at that point (18 real shift/reduce conflicts -
 * see the current implementation's "C: compatibilidade" section). The lexer can,
 * because - unlike the parser - it can look as many raw tokens ahead
 * as it needs to before deciding, and it already has exactly the
 * information required: a tag's Sym carries Ttypename once fully
 * declared (rawlex() already returns that lexval), so "is this tag
 * already a real type" is a single lookup, not a guess.
 *
 * Up to two raw tokens of lookahead, buffered here and replayed
 * before scanning more: 1) the token right after Taggregate/Tunion -
 * if it isn't an already-known Ttypename (a fresh tag being named for
 * the first time, or none at all - `struct {`), this is definitely a
 * definition, nothing to collapse; 2) if it IS one, one more token to
 * see whether a `{` follows - if so, this is a legitimate
 * redefinition-with-body (ztag already has its own Ttypename
 * alternative for exactly this - e.g. `typedef struct Foo Foo;`
 * forward-declared, then `struct Foo { ... };` given a real body
 * later, both real C and already-working Alef), so nothing to
 * collapse there either. Only when neither holds - the tag is
 * already a real type AND no body follows - is this a bare
 * reference: the Taggregate/Tunion token is dropped entirely and the
 * tag's own Ttypename is returned in its place, so the parser sees
 * exactly what it already knows how to do with a bare `Foo` (xtname's
 * plain `Ttypename` alternative), no new grammar needed.
 *
 * A third, related case, also decided here rather than in the
 * grammar: a fresh tag forward-declared INLINE, as part of the very
 * statement that first uses it, whenever what follows makes clear it
 * can only ever be used opaquely (behind a pointer) or as a typedef
 * source - never as the tag of a `{ members }` body. Two real C
 * shapes hit this:
 *   - `typedef struct Tag Alias;` (`typedef struct lua_State
 *     lua_State;`) - Tag followed by a second identifier (the alias).
 *   - `struct Tag *name;` (`struct CallInfo *i_ci;`, as a field,
 *     parameter, or plain variable - real C's everyday opaque-handle
 *     pattern, never given a body anywhere in the file that uses it
 *     this way) - Tag followed directly by `*`.
 * The first shape was tried as a new `ztname` grammar alternative and
 * reverted: it shares its exact two-token prefix (`Taggregate Tid`)
 * with Alef's own, already-working `typedef aggr Foo;` (Foo the ALIAS
 * of an anonymous placeholder aggr there, not a tag) - genuinely
 * ambiguous with one token of lookahead, and bison's default
 * resolution silently picks the wrong one. The lexer resolves both
 * shapes the same way as the bare-reference case above: one more
 * token of lookahead than the parser's own limit allows. After a
 * FRESH tag (case 1 above), peek one further token: if it's another
 * identifier or a `*`, the tag is forward-declared right here -
 * exactly like decl's own bare `Taggregate Tid ';'` rule does, just
 * triggered from the lexer instead of a grammar action - and its own
 * Ttypename is returned in Taggregate/Tunion's place, same collapse
 * as case 2. Anything else after the fresh tag (`;`, `{`, ...) is
 * unambiguous already: case 1 above already left it correctly
 * buffered.
 *
 * (Not handled, and not reachable from valid C/Alef either way:
 * Taggregate/Tunion immediately following another Taggregate/Tunion,
 * e.g. malformed input like `struct struct` - the single-slot-per-
 * lookahead-step buffering below assumes that never happens.)
 */
static int	pushtok[8];
static YYSTYPE	pushval[8];
static int	npush;

/*
 * The last TWO tokens yylex() (below) actually returned - see that
 * function's own wrapper (`yylex()`/`yylex_()`) and the "`byte` right
 * after `*`" note further down for why this needs to persist across
 * separate calls, unlike pushtok[]/pushval[] just above (which only
 * ever look FORWARD, never back). Two deep, not just one: telling a
 * struct/union body's own opening `'{'` apart from a compound
 * statement's or an initializer's (this file's own `aggrdepth` note,
 * just below) needs to see past an optional tag name (`struct Tag {`
 * - `lasttok` alone would only ever see the tag, never `Taggregate`
 * itself; `struct {` - anonymous, `lasttok` alone already suffices,
 * but the two-token check handles both shapes uniformly).
 */
static int	lasttok, lasttok2;
static int	bracegen = -1;	/* aggrgen when the last `}` was returned */

/*
 * Where a packed/aligned attribute goes: right after `struct`/`union`
 * (or its tag) - the aggregate about to be built; right after its `}` -
 * that aggregate (already built: relayout(), or about to be); anywhere
 * else - the declarator being declared (pendalign, takealign()).
 */
static void
applyattr(void)
{
	int aggrctx;

	if(!attrpacked && !attraligned)
		return;
	/* rawprev, not lasttok: yylex_() may already be peeking past
	 * `struct` when the attribute after it is read */
	aggrctx = rawprev == Taggregate || rawprev == Tunion ||
		lasttok == Taggregate || lasttok == Tunion ||
		((lasttok == Tid || lasttok == Ttypename) &&
		 (lasttok2 == Taggregate || lasttok2 == Tunion));
	if(!aggrctx && lasttok == '}' && lastaggr != nil && aggrgen != bracegen) {
		/* the body just closed was built already */
		lastaggr->packed |= attrpacked;
		if(attraligned > lastaggr->alignreq)
			lastaggr->alignreq = attraligned;
		relayout(lastaggr);
	} else if(aggrctx || lasttok == '}' || rawprev == '}') {
		aggrpacked |= attrpacked;
		if(attraligned > aggralign)
			aggralign = attraligned;
	} else if(attraligned > pendalign)
		pendalign = attraligned;
	attrpacked = 0;
	attraligned = 0;
}

int
takealign(void)
{
	int a;

	a = pendalign;
	pendalign = 0;
	return a;
}
static int	indesig, desigbr;	/* inside a C99 designator chain (yylex()) */

/*
 * Whether the lexer is currently somewhere inside a struct/union
 * body's own `'{' ... '}'` - vix/'s own real trigger: `struct Line {
 * ...; Cell cells[]; };`, a real C99 flexible array member (an EMPTY-
 * bracket array as a struct's own trailing member, not a function
 * parameter - applyarray()'s own `isparam` bypass in type3.c doesn't
 * cover this shape, and struct members share the exact same grammar
 * production as an ordinary local/global `decl` - parl.y's `memberlist:
 * decl`, no dedicated "this decl is a struct member" grammar action to
 * hang a real parser-side flag off of). Tracked here, at the LEXER
 * level, instead of threading a new parameter through applytype()'s/
 * applyarray()'s whole call chain (decl.c, parl.y, in several places -
 * substantially more invasive, and every one of those call sites would
 * need to know "am I inside a struct body" too, which is exactly this
 * same problem one level up) or adding bison mid-rule actions to every
 * one of the half-dozen `'{' memberlist '}'` grammar alternatives
 * (typespec's struct/union/ADT forms - real shift/reduce-conflict risk
 * for a change this narrow). A `'{'` is a struct/union body's own
 * opening brace if and only if it immediately follows `Taggregate`/
 * `Tunion` (anonymous: `struct {`) or a tag right after one of those
 * (`struct Tag {`) - `lasttok`/`lasttok2` above already carry exactly
 * that; nothing else in C's grammar ever puts `'{'` directly after
 * `struct`/`union` or a tag naming one. `bracekind[]`/`bracedepth` (a
 * plain stack, arbitrary real C nesting depth never exceeds this
 * project's own existing fixed-size-array conventions elsewhere -
 * pushtok[]/pushval[] just above included) remembers, for every
 * CURRENTLY open brace, whether IT was one of these - needed so the
 * matching `'}'` decrements `aggrdepth` only when the brace it closes
 * genuinely was a struct/union body, not, say, a function body or
 * compound statement nested right inside one.
 */
static int	aggrdepth;
static int	bracekind[64];
static int	bracedepth;

int
inaggrbody(void)
{
	return aggrdepth > 0;
}

static int
nextraw(YYSTYPE *val)
{
	int t;

	t = rawlex();
	*val = yylval;
	return t;
}

/*
 * Is t one of the tokens that can legally start an `expr` (parl.y)?
 * Used only by yylex()'s own ternary-vs-OCSND disambiguation, right
 * below - the exact FIRST(expr) set, read straight off this
 * grammar's own generated parse tables (bison -v's y.output, the
 * state reached right after `'.' stag` - `zelist: '.' stag . expr`),
 * not derived by hand, so it stays correct even if expr's own
 * alternatives change later (re-derive from y.output again then).
 */
static int
startsexpr(int t)
{
	switch(t) {
	case '?': case '&': case '+': case '-': case '*': case '.':
	case '(': case '!': case '~': case '$':
	case Tid: case Tconst: case Tsname: case Tfconst: case Tsfconst: case Tlfconst: case Tstring:
	case Tstorage: case Talignof: case Tcomm: case Tdec: case Tinc: case Tnil:
	case Tzerox: case Tvastart: case Tvaarg: case Tvaend: case Tvacopy: case Tgeneric: case Toffsetof: case Tstaticassert:
	/* added with their grammar rules: `&&label`, `({ })`, imaginary
	 * constants, __real__/__imag__ */
	case Tandand: case Tsexpr: case Tifconst: case Tsifconst: case Tlifconst:
	case Trealpart: case Timagpart:
		return 1;
	}
	return 0;
}

/* Mirrors rawlex()'s own Ttypename case exactly (see above): builds
 * the ltype value a Ttypename token carries for the given, already-
 * classified symbol. */
static void
mktypename(Sym *s, YYSTYPE *val)
{
	Type *t;

	t = abt(TXXX);
	if(s->ltype)
		*t = *(s->ltype);
	else
		t->sym = s;
	val->ltype.t = t;
	val->ltype.s = s;
}

/*
 * Merges `*v` (a Tstring already read via nextraw()) with every
 * immediately adjacent Tstring that follows it (real C's own
 * translation-phase-6 string concatenation - `if(t == Tstring)`'s own
 * note, below, has the full story). Returns the first NON-Tstring
 * token reached, via `*vout`/the return value - the caller's own job
 * to push back, not this function's: WHERE it goes in the shared
 * pushback buffer depends on what else the caller might still need to
 * push there too (the '?' disambiguation's own one-token lookahead,
 * below, needs BOTH the merged string AND this terminator pushed
 * back, in that order, since it already consumed the string itself
 * as ITS OWN lookahead token - an ordinary top-level Tstring, with
 * nothing else of its own to push, only ever needs this one slot).
 */
static int
mergestrings(YYSTYPE *v, YYSTYPE *vout)
{
	int t2;
	YYSTYPE v2;
	char *merged;
	long len1, len2;

	for(;;) {
		t2 = nextraw(&v2);
		if(t2 != Tstring) {
			*vout = v2;
			return t2;
		}
		/*
		 * `memcpy`, not `smprint("%s%s", ...)` - eatstring()'s own
		 * note has the full story: either piece can legitimately
		 * contain a real embedded NUL byte (a `\0` escape mid-
		 * string, not just the trailing terminator every literal
		 * already gets for free), which a NUL-terminated-string
		 * formatter like smprint's own "%s" would silently stop
		 * copying at - same for the old `strlen(merged)+1` here,
		 * re-truncating the COMBINED length right back down after
		 * the copy. `->len` (already the real byte count, terminator
		 * included, for each already-correctly-tracked piece) drives
		 * both the allocation size and the copy directly instead.
		 */
		len1 = v->string->len - 1;
		len2 = v2.string->len - 1;
		merged = malloc(len1+len2+1);
		memcpy(merged, v->string->string, len1);
		memcpy(merged+len1, v2.string->string, len2);
		merged[len1+len2] = '\0';
		v->string->string = merged;
		v->string->len = len1+len2+1;
	}
}

/*
 * C: `typedef unsigned char byte;`, `typedef unsigned int uint;` (LPeg's
 * lptypes.h) - an Alef-only type spelling right after a base type, and
 * followed by what ends a declarator, is the name being declared, not a
 * second base type (`char char` is not C). Sticky, like the `*byte`
 * rewrite: from here on the spelling is an ordinary name (a typedef, once
 * declared as one). Code that uses these spellings as types never
 * declares them, so it is unaffected. Applied to every token yylex_()
 * returns, including one an earlier look-ahead already read.
 */
static int
declname(int t, YYSTYPE *v)
{
	YYSTYPE v2;
	int t2;

	if(!cmode || v->sym == nil ||
	   !(t == Tchar || t == Tuint || t == Tlint || t == Tluint || t == Tsint || t == Tsuint) ||
	   !(strcmp(v->sym->name, "byte") == 0 || strcmp(v->sym->name, "uint") == 0 ||
	     strcmp(v->sym->name, "lint") == 0 || strcmp(v->sym->name, "ulint") == 0 ||
	     strcmp(v->sym->name, "sint") == 0 || strcmp(v->sym->name, "usint") == 0) ||
	   !(lasttok == Tchar || lasttok == Tint || lasttok == Tcshort ||
	     lasttok == Tclong || lasttok == Tcunsigned || lasttok == Tcsigned ||
	     lasttok == Tfloat || lasttok == Ttypename))
		return t;
	if(npush == 0) {
		t2 = nextraw(&v2);
		pushtok[0] = t2;
		pushval[0] = v2;
		npush = 1;
	}
	t2 = pushtok[0];
	if(t2 == ';' || t2 == ',' || t2 == '=' || t2 == '[' || t2 == '(' || t2 == ')') {
		v->sym->lexval = Tid;
		return Tid;
	}
	return t;
}

static int
yylex_(void)
{
	int t, t2, t3, t4, i;
	YYSTYPE v, v2, v3, v4;

	if(npush > 0) {
		yylval = pushval[0];
		t = pushtok[0];
		npush--;
		for(i = 0; i < npush; i++) {
			pushtok[i] = pushtok[i + 1];
			pushval[i] = pushval[i + 1];
		}
		return declname(t, &yylval);
	}

	t = nextraw(&v);
	if(tagarmed) {
		tagarmed = 0;
		if((t == Tid && v.sym == tagsym) ||
		   (t == Ttypename && v.ltype.s == tagsym)) {
			/*
			 * Alef's cosmetic `struct Foo {...} Foo;` repeats the
			 * tag after `}` - skip it. Real C's
			 * `struct Foo {...} Foo[1];` / `Foo = ...;` / `*Foo;`
			 * (musl's `builtin_tls[1]`) uses the SAME spelling as
			 * a declarator: peek one token; a declarator-start
			 * keeps this name as Tid instead of discarding it.
			 * Bare `;` stays Alef's no-op skip (cmode still gets
			 * `struct Foo {...} Foo;` as a variable via the peek
			 * of `;` being treated as C when cmode is set).
			 */
			t2 = nextraw(&v2);
			if(t2 == '[' || t2 == '=' || t2 == '*' || t2 == ',' ||
			   t2 == '(' || (cmode && t2 == ';')) {
				if(t == Ttypename) {
					t = Tid;
					v.sym = tagsym;
				}
				pushtok[0] = t2;
				pushval[0] = v2;
				npush = 1;
			} else
				t = t2, v = v2;
		}
	}
	/*
	 * `char *byte`/`uint8_t *byte` - vix/'s own real trigger (a
	 * large, unmodified real C editor): `byte` is BOTH Alef's own
	 * synonym for `char` (lex.c's own keyword table: `{"byte",
	 * Tchar}`, same token as real `char` itself - see cshim/stdint.h's
	 * own `typedef byte uint8_t;`) AND, throughout vix/'s own real C
	 * source, an utterly ordinary out-parameter name for "the one
	 * byte this function reads/writes" (`text_byte_get(..., char
	 * *byte)` and friends). The `Typename check`/`Typename Typename`
	 * fix just below this function (peeking FORWARD for a declarator
	 * name immediately after a base type) can't catch this specific
	 * shape: a `*` sits between the base type and `byte` here, so the
	 * token immediately following the base type is `'*'`, not `byte`
	 * itself - `byte` only ever becomes the CURRENT token on a LATER,
	 * separate call to this function, with no memory a `*` came right
	 * before it unless something outside pushtok[]/pushval[] (which
	 * only ever looks forward) remembers that. `lasttok` (just above)
	 * is that memory. A base type can never be followed directly by
	 * `*` and then ANOTHER base type in real, legal C (`char *char`
	 * is not a thing) - so seeing `Tchar` spelled "byte" right after
	 * `*` is unambiguous, the same reasoning as the sticky, permanent
	 * `v.sym->lexval = Tid` rewrite the `check` fix below already
	 * uses (every LATER plain reference to the same spelling, e.g.
	 * `byte == '\n'`, is an ordinary symbol-table lookup after that -
	 * this only ever needs to fire once per spelling).
	 */
	if(t == Tchar && v.sym != nil && lasttok == '*' &&
	   strcmp(v.sym->name, "byte") == 0) {
		t = Tid;
		v.sym->lexval = Tid;
	}
	t = declname(t, &v);
	/*
	 * C: `goto Name` — Name may spell a typedef; labels are their own
	 * namespace, so the token after Tgoto is always an ordinary Tid.
	 */
	if(cmode && lasttok == Tgoto && t == Ttypename && v.ltype.s != nil) {
		yylval.sym = v.ltype.s;
		return Tid;
	}
	if(t == Tstring) {
		/*
		 * Real C's adjacent-string-literal concatenation
		 * (translation phase 6 - `"" "not enough memory"`,
		 * lstring.c's own MEMERRMSG, most often seen exactly
		 * like this: an empty literal a macro prepends
		 * unconditionally, concatenated onto the real text next
		 * to it) - Alef's own grammar has no rule at all for two
		 * Tstring tokens in a row, a real syntax error otherwise.
		 * Merged right here, in the *lexer*, into one Tstring
		 * carrying the combined text - the parser never needs to
		 * know this happened, same as C's own translation-phase
		 * split (concatenation happens before parsing proper,
		 * not as a grammar rule). mergestrings() (below) is shared
		 * with the '?' disambiguation's own one-token lookahead,
		 * just below - see its own note on why it needs this too.
		 */
		t2 = mergestrings(&v, &v2);
		pushtok[0] = t2;
		pushval[0] = v2;
		npush = 1;
	}
	if(t == '?') {
		/*
		 * Real C's ternary (`cond ? a : b` - expr's own port note
		 * in parl.y) and Alef's own postfix `?` (`term '?'` -
		 * OCSND, a channel send-ready query - samples/09_alt.l,
		 * 13_buffered_chan.l) both shift on the exact same bare '?'
		 * token right after a term/expr, and no amount of bison
		 * precedence fixes that: the ambiguity is which RULE to
		 * reduce through once something else follows, not which of
		 * two tokens this is - LALR(1) can't tell "shift toward
		 * continuing a ternary" from "shift `?` onto term, about to
		 * reduce OCSND" with only the `?` itself to go on
		 * (confirmed: the grammar's default, shift, silently always
		 * picked OCSND's own path, breaking every real ternary -
		 * `1 ? 2 : 3` failed with "syntax error near symbol '2'").
		 * Resolved the same way as every other genuinely
		 * LALR(1)-unresolvable case in this file: the *lexer*
		 * decides, using a lookahead this parser doesn't get - a
		 * real ternary's `?` is always immediately followed by the
		 * START of its middle expr, while OCSND's own `?` never is
		 * (`c?` stands alone as a complete expression - a case
		 * guard's own `:`, `13_buffered_chan.l`'s own `c?)` as a
		 * plain function argument, ...; first tried keying only on
		 * an immediately-following `:`, which missed that second,
		 * equally real shape). Peeking past '?' and returning the
		 * distinct Tcsnd token whenever what follows CAN'T start an
		 * expression (startsexpr(), below - term's own grammar now
		 * shifts on Tcsnd, not '?', for OCSND) leaves plain '?'
		 * exclusively to the ternary - and to OCRCV's own prefix
		 * `'?' castexpr`, always followed by the same set.
		 */
		/*
		 * `n ? "0x%" FRMLEN "x" : ...` (lstrlib.c's own real
		 * trigger, unmodified Lua 5.4) - this peek can itself land on
		 * a Tstring that has more adjacent literals following it;
		 * mergestrings() (below) needs to run on THIS Tstring too,
		 * same as the ordinary top-level case just above, or the
		 * un-merged pieces reach the parser as two bare Tstring
		 * tokens in a row with no grammar rule for that shape ("syntax
		 * error, near symbol 'n'" - a real bug found compiling real
		 * lstrlib.c). Two slots pushed back here instead of one
		 * (pushtok[]/pushval[] are sized for exactly this): the fully-
		 * merged string itself (returned next) AND whatever token
		 * ends its own concatenation run (returned after that) -
		 * `mergestrings()` only merges the STRING value in place,
		 * leaving this call site in charge of its own pushback
		 * bookkeeping, since a plain top-level Tstring (just above)
		 * only ever needs ONE slot for that same terminator.
		 */
		t2 = nextraw(&v2);
		/*
		 * `union arg arg; ... arg.p ? arg.p : "(null)"` (musl
		 * vfprintf): the tag and the variable share a Sym. rawlex
		 * yields Ttypename for that name; without an instance→Tid
		 * rewrite here, startsexpr() rejects it and this `?` is
		 * misclassified as Tcsnd (Alef channel probe), breaking
		 * the ternary. Prefer the in-scope variable, same as the
		 * Ttypename+'.' / '[' paths below.
		 */
		if(t2 == Ttypename && v2.ltype.s != nil &&
		   v2.ltype.s->instance != nil) {
			v2.sym = v2.ltype.s;
			t2 = Tid;
		}
		if(t2 == Tstring) {
			t3 = mergestrings(&v2, &v3);
			pushtok[0] = t2;
			pushval[0] = v2;
			pushtok[1] = t3;
			pushval[1] = v3;
			npush = 2;
		} else {
			pushtok[0] = t2;
			pushval[0] = v2;
			npush = 1;
		}
		yylval = v;
		return startsexpr(t2) ? t : Tcsnd;
	}
	/*
	 * Tset (real C's `enum` - lex.c's own keyword table maps it
	 * straight onto Alef's native `set`) joins Taggregate/Tunion here
	 * too: `enum Tag` needs the exact same "bare reference to an
	 * already-declared tag" collapse (real C's `cast(enum OpMode,
	 * ...)`, lopcodes.h, reached again long after `enum OpMode
	 * {...};` first declared it - lopcodes.c) and the exact same
	 * "fresh tag, body follows" replay (real C's `typedef enum Tag
	 * {...} Tag;`, lcode.h's `BinOpr`/`UnOpr`, lstrlib.c's
	 * `KOption`), for the same underlying reason: unlike
	 * struct/union, a C enum can never be forward-declared without a
	 * body (no such thing as an incomplete enum), so every occurrence
	 * of `enum Tag` this port has actually hit is one of these two
	 * shapes, never the opaque-pointer-to-incomplete-type shape
	 * struct/union also handle above (harmless if it ever were: the
	 * `Tid`/`*`-after-fresh-tag branch below is generic, not
	 * struct/union-specific, and Alef's own native `set` has no
	 * samples/tests exercising a bare `set Tag;` reference today to
	 * regress).
	 */
	if(t != Taggregate && t != Tunion && t != Tset) {
		/*
		 * `Typename check` - Alef's own `check` keyword (Tcheck,
		 * parl.y's `nlstmnt: Tcheck expr info ';'`) used as a plain
		 * DECLARATOR name instead (real C's own `lua_Number check =
		 * ...;`, lobject.c's tostringbuffFloat() - unmodified Lua
		 * 5.4). Real C's identifier space is unrestricted; Alef
		 * reserving a common English word collides with it sooner or
		 * later - `check` is the first one this port's own real-C-
		 * source testing has actually hit. A fresh Alef `check`
		 * statement can only ever be the FIRST token of a new
		 * statement - never immediately after a type name, which is
		 * always mid-DECLARATION - so this one position is completely
		 * unambiguous: whatever the next raw token is, if it's Tcheck,
		 * it's really this variable's own name, not the keyword.
		 * Peeked and, if so, overridden right here (replayed through
		 * the same pushtok[]/pushval[] buffer every other lookahead in
		 * this function already uses) - `check`'s own Sym (v2.sym) is
		 * already correct for a plain Tid: rawlex()'s own new default
		 * case, just above, populates yylval.sym for every keyword
		 * hit, not only a plain identifier's.
		 *
		 * Covers Ttypename AND every base type keyword (Tint/Tvoid/...
		 * - lparser.c's own real trigger for the broadening, `static
		 * void check (LexState *ls, int c) {...}`, a real FUNCTION
		 * named `check`: the token right before it is `Tvoid`, not
		 * Ttypename at all - the original, narrower version of this
		 * fix only caught a typedef'd type name, not a builtin one).
		 * Still NOT `*`/`]` declarator continuation (`int *check`) -
		 * no real collision found for that shape yet; broadening
		 * further should wait for one, not be guessed ahead of it.
		 *
		 * This one occurrence isn't the only one that matters, though:
		 * `check` declared this way gets READ again later too (`return
		 * check;`) - plain ordinary variable references, same as any
		 * other local, but each one is a SEPARATE, later call to this
		 * function with no idea a declarator once proved this spelling
		 * isn't really the keyword here. Unlike the "one-shot
		 * exception" just above (`nextid` - deliberately only the very
		 * next resolution, a typedef tag/alias sharing one spelling
		 * ONCE), this needs to stick: once real C source has used
		 * `check` as an ordinary declarator anywhere in this file,
		 * every later occurrence of the exact same spelling means the
		 * same thing a real symbol table would already guarantee for
		 * any other identifier - so the reclassification is written
		 * back onto the Sym itself (permanently, not just this one
		 * token), the same field rawlex()'s own switch already reads
		 * to decide what to return for every future lookup of it.
		 */
		if(t == Ttypename || t == Tlint || t == Tluint || t == Tint ||
		   t == Tuint || t == Tsint || t == Tsuint || t == Tchar ||
		   t == Tfloat || t == Tsfloat || t == Tvoid || t == Tcunsigned ||
		   t == Tcsigned || t == Tcshort || t == Tclong){
			t2 = nextraw(&v2);
			/*
			 * `typedef unsigned u_int, uint;` - musl's own real
			 * <sys/types.h> (`u_int`/`uint`, `u_long`/`ulong` -
			 * `ulong` doesn't collide, no Alef keyword spelled that
			 * way, but `uint` does). Alef's own native FUSED integer
			 * type names (`uint`/`sint`/`lint`/`ulint`/`usint` -
			 * `xtname`'s own single-keyword alternatives) are
			 * ordinary English-looking words real C reuses as
			 * identifiers just as readily as `check` does (`uint`
			 * specifically is an extremely common shorthand for
			 * `unsigned int`) - this port's own reservation of them
			 * collides sooner or later the same way.
			 *
			 * MUST reuse THIS block's own `t2`/`v2` (already fetched
			 * just above), not a separate `nextraw()` of its own: an
			 * earlier version of this fix lived in its own standalone
			 * block, peeking independently BEFORE this one ever ran -
			 * for any `t2` that wasn't itself `,`/`;` (the common
			 * case, `uint x;`), that block pushed `t2` back, then
			 * THIS block's own `nextraw()` call fetched the NEXT raw
			 * token instead (silently skipping over `t2` for good,
			 * since both blocks write the identical `pushtok[0]`
			 * slot) - a real, confirmed regression (`uint x[3];`
			 * lost its own declarator name entirely, surfacing as a
			 * downstream "syntax error near symbol '3'" instead of
			 * anywhere near the actual corruption), caught by `make
			 * test` (`libalef/std/rand.l`'s own real `intern uint
			 * rng_vec[LEN];`) - fixed by folding this into the same
			 * peek every sibling case here already shares instead.
			 *
			 * Peeking ONE token is enough: a real TYPE reference is
			 * never followed directly by `,`/`;` alone (a declaration
			 * needs at least a name after its base type) - so seeing
			 * one of these fused keywords immediately followed by
			 * either is unambiguous, real declarator-name use.
			 * Deliberately narrower than that: not `)`/`='/`['` too -
			 * `(uint)x` is a perfectly ordinary CAST using this same
			 * real fused type; no real trigger yet for disambiguating
			 * that shape, so it isn't guessed at here. One-shot, not
			 * sticky like `check`'s own permanent rewrite: every
			 * occurrence caught this way is, by construction, a
			 * `typedef` declarator target - `newtype()` (decl.c)
			 * already reclassifies the Sym to a real `Ttypename` once
			 * that declaration finishes, nothing needs to remember
			 * this past the one token it was decided for.
			 */
			/* Not a type list, though: `tuple(lint, int)` has one of
			 * these types followed by a comma too, right after `(` or
			 * `,` - where a typedef's declarator name never is. C
			 * headers read from an Alef file still need the `;` case
			 * (<sys/types.h>'s `typedef unsigned int uint;`). */
			if((t == Tuint || t == Tsint || t == Tlint || t == Tluint ||
			    t == Tsuint) && v.sym != nil &&
			   (t2 == ';' || (t2 == ',' && (cmode || (lasttok != '(' && lasttok != ','))))){
				YYSTYPE tv;

				tv = v;	/* keeps the token's position */
				tv.sym = v.sym;
				pushtok[0] = t2;
				pushval[0] = v2;
				npush = 1;
				yylval = tv;
				return Tid;
			}else if(cmode && t == Ttypename && t2 == ':' && v.ltype.s != nil){
				/*
				 * Label `Name:` whose spelling equals a typedef.
				 * Labels are a separate namespace from ordinary
				 * identifiers; the grammar wants Tid before ':'.
				 */
				pushtok[0] = t2;
				pushval[0] = v2;
				npush = 1;
				yylval.sym = v.ltype.s;
				return Tid;
			}else if(t2 == Tcheck && v2.sym != nil){
				t2 = Tid;
				v2.sym->lexval = Tid;
				pushtok[0] = t2;
				pushval[0] = v2;
				npush = 1;
			}else if(t2 == Tchar && v2.sym != nil &&
			         strcmp(v2.sym->name, "byte") == 0){
				/*
				 * `char byte, ...;` / `size_t byte(...)` - the SAME
				 * `byte`-vs-`char` collision as this file's own
				 * `lasttok == '*'` note further up (`char *byte`),
				 * one token closer: no `*` here at all, `byte` sits
				 * immediately after the preceding base type (`t`)
				 * itself, so THIS peek (already built for `check`,
				 * just above) catches it directly instead. Sticky,
				 * same as `check`'s own fix: `v.sym->lexval` is
				 * `byte`'s own Sym, shared by every occurrence of
				 * this exact spelling from here on.
				 */
				t2 = Tid;
				v2.sym->lexval = Tid;
				pushtok[0] = t2;
				pushval[0] = v2;
				npush = 1;
			}else if(t2 == Ttypename && v2.ltype.s != nil){
				/*
				 * Declarator name whose spelling equals a typedef
				 * (C) or a tag (Alef unified namespace): `typedef int
				 * T; int T;`, `typedef struct bar bar; struct bar {
				 * int bar; };`, and Alef `int sigaction(...)`
				 * after `struct sigaction`. Peek one more token;
				 * `,`/`)`/`;`/`=`/`[`/`(` mark a declarator name.
				 */
				t3 = nextraw(&v3);
				/*
				 * `int stat, const char *fname` - cshim/sys/stat.h's
				 * own real trigger, real unmodified system
				 * <lua5.4/lauxlib.h>: `luaL_fileresult(lua_State*,
				 * int stat, const char *fname)` - the SAME
				 * `sigaction`-style collision as this block's own
				 * `'('` case just above (this shim's own `struct
				 * stat {...}` - sys/stat.h - makes "stat" a real
				 * Ttypename tag too), but as a plain PARAMETER/
				 * variable name instead of a function's. `'('`
				 * alone was too narrow: real C also uses a
				 * colliding spelling as an ordinary declarator name
				 * immediately followed by `,`/`)`/`;`/`=`/`[` (a
				 * parameter list's own separator/terminator, a
				 * bare declaration's terminator, an initializer, an
				 * array bound) - every one of those tokens is
				 * exactly as unambiguous as `'('` already was: real
				 * C's grammar never has a bare type-specifier
				 * immediately followed by any of them either.
				 */
				if(t3 == '(' || t3 == ',' || t3 == ')' || t3 == ';' ||
				   t3 == '=' || t3 == '['){
					YYSTYPE tv;

					tv = v2;	/* keeps the token's position */
					tv.sym = v2.ltype.s;
					pushtok[0] = Tid;
					pushval[0] = tv;
				}else{
					pushtok[0] = t2;
					pushval[0] = v2;
				}
				pushtok[1] = t3;
				pushval[1] = v3;
				npush = 2;
			}else if(t2 == '['){
				/*
				 * `builtin_tls[0]` after `struct builtin_tls { }
				 * builtin_tls[1];` - a VALUE index on a variable
				 * whose name equals its tag.  Prefer the instance
				 * (value) reading over the unnamed-array-parameter
				 * / variant-instantiation paths below.  In C mode
				 * csymtab already classifies the object as Tid.
				 */
				if(!cmode && t == Ttypename && v.ltype.s != nil &&
				   v.ltype.s->instance != nil){
					pushtok[0] = t2;
					pushval[0] = v2;
					npush = 1;
					yylval.sym = v.ltype.s;
					return Tid;
				}
				/*
				 * `unsigned short [3]` - musl's own real <stdlib.h>
				 * (`erand48`/`nrand48`/`jrand48`/`seed48`), an
				 * UNNAMED array function parameter with no `*` at
				 * all: `parl.y`'s own `xtname` has a pre-existing
				 * alternative, `Ttypename '[' variant ']'` (Alef's
				 * native polymorphic ADT variant-instantiation
				 * syntax, `variant`'s own rule) - a real, genuine
				 * LALR(1) ambiguity right here (confirmed with
				 * `bison -Wcounterexamples`, not by inspection: 4
				 * shift/reduce conflicts found against the 2
				 * expected, both new ones on token `[`), since after
				 * any of this block's own trigger tokens reduces to
				 * `xtname`, seeing `[` next could mean EITHER "start
				 * a real array-size parameter declarator" or
				 * "continue `Ttypename`'s own bracket alternative" -
				 * genuinely needs a SECOND token of lookahead (what
				 * comes right after `[`) to tell apart, one more than
				 * plain LALR(1) has. `variant` (a comma list of
				 * `typecast`s - always a TYPE) can NEVER start with a
				 * raw integer/character constant (`Tconst`) - so
				 * `[` immediately followed by `Tconst` is completely
				 * unambiguous: it can only be a real array size,
				 * never a variant instantiation, no matter what
				 * follows after that. Peeking one token further
				 * (`t3`) and, when it really is `Tconst`, relabels
				 * THIS `[` as a distinct token (`Tarraylb`, parl.y's
				 * own new `arg: xtname Tarraylb zexpr ']'`
				 * alternative) that the existing `Ttypename '['
				 * variant ']'` rule never uses - resolved entirely in
				 * the lexer, same technique as `struct Tag`/`Typename
				 * check`/`enum Tag` above, not a grammar-level
				 * `%expect` bump (this project's own established
				 * discipline throughout the current implementation: a genuine
				 * ambiguity gets DISAMBIGUATED, never just silenced).
				 * Anything else after `[` (an identifier, another
				 * type keyword, ...) replays `t2`/`t3` completely
				 * unchanged - still exactly as ambiguous/unsupported
				 * as before this fix for every shape that isn't a
				 * bare constant, deliberately: this port has no real
				 * trigger for those yet, so it doesn't guess.
				 *
				 * `t3 == ']'` (completely EMPTY brackets, `gid_t []`
				 * - musl's own real <unistd.h>, `int getgroups(int,
				 * gid_t []);`) is just as unambiguous, for a
				 * different reason: `variant` can NEVER be empty
				 * (`variant: typecast | typecast ',' variant`, no
				 * empty alternative) and neither can `Tchannel '('
				 * variant ')' bufdim`'s own `bufdim` (`'[' expr ']'`
				 * - `expr`, not `zexpr`, never empty either) - the
				 * OTHER real conflict `bison -Wcounterexamples`
				 * found once this fix's own first version added
				 * competition for `[` right after `xtname` (2 new
				 * conflicts that time, not 1: `variant` and
				 * `bufdim`). Reclassified to ITS OWN distinct token,
				 * `Tarrayelb` - reusing `Tarraylb` here would be
				 * wrong: `parl.y`'s `Tarraylb` alternative always
				 * expects a `Tconst` right after it, which an empty
				 * pair never has.
				 */
				t3 = nextraw(&v3);
				if(t3 == Tconst || (cmode && t3 == Tid)){
					pushtok[0] = Tarraylb;
					pushval[0] = v2;
				}else if(t3 == ']'){
					pushtok[0] = Tarrayelb;
					pushval[0] = v2;
				}else{
					pushtok[0] = t2;
					pushval[0] = v2;
				}
				pushtok[1] = t3;
				pushval[1] = v3;
				npush = 2;
			}else if(t2 == Tcunsigned || t2 == Tcsigned ||
			         t2 == Tcshort || t2 == Tclong ||
			         ((t == Tcunsigned || t == Tcsigned || t == Tcshort || t == Tclong) &&
			          t2 == Tchar)){
				/*
				 * `unsigned short [3]` itself, not the simpler
				 * single-keyword `short [3]`/`int [3]` the `t2 ==
				 * '['` branch just above already covers on its own:
				 * a combinable C width/sign modifier (`unsigned`)
				 * immediately followed by ANOTHER one (`short`) -
				 * `t2` here is the second keyword, still one token
				 * short of the `[` this whole fix cares about.
				 * Pushing `t2` back the plain, unchanged way (this
				 * block's own final `else` fallback, further below)
				 * would lose the chance: once repopped from
				 * `pushtok[]/pushval[]` on a LATER call to this
				 * function, `npush > 0`'s own early `return t;`
				 * (top of this function) skips this entire lookahead
				 * block, and `short` would never get its OWN peek
				 * done at all despite being one of this same block's
				 * own trigger tokens. Peeking one MORE token (`t3`)
				 * here instead, before ever committing to a plain
				 * pushback, gives `short` the exact same treatment
				 * it would have gotten as a fresh `t` - only one
				 * extra combinable keyword handled (matching this
				 * exact real trigger, `unsigned short` - a third
				 * combinable keyword, `unsigned long long [3]`, has
				 * no real trigger yet and would need widening this
				 * same way, not guessed ahead of one).
				 */
				t3 = nextraw(&v3);
				if(t3 == '['){
					t4 = nextraw(&v4);
					if(t4 == Tconst || (cmode && t4 == Tid)){
						pushtok[0] = t2;
						pushval[0] = v2;
						pushtok[1] = Tarraylb;
						pushval[1] = v3;
						pushtok[2] = t4;
						pushval[2] = v4;
					}else if(t4 == ']'){
						pushtok[0] = t2;
						pushval[0] = v2;
						pushtok[1] = Tarrayelb;
						pushval[1] = v3;
						pushtok[2] = t4;
						pushval[2] = v4;
					}else{
						pushtok[0] = t2;
						pushval[0] = v2;
						pushtok[1] = t3;
						pushval[1] = v3;
						pushtok[2] = t4;
						pushval[2] = v4;
					}
					npush = 3;
				}else if(t3 == Tclong || t3 == Tcshort || t3 == Tcunsigned ||
				         t3 == Tcsigned || t3 == Tint || t3 == Tchar){
					/* `unsigned long long [2]`: a third keyword before `[` */
					t4 = nextraw(&v4);
					pushtok[0] = t2;
					pushval[0] = v2;
					pushtok[1] = t3;
					pushval[1] = v3;
					if(t4 == '['){
						int t5;
						YYSTYPE v5;

						t5 = nextraw(&v5);
						pushtok[2] = (t5 == Tconst || (cmode && t5 == Tid)) ? Tarraylb : t4;
						pushval[2] = v4;
						pushtok[3] = t5;
						pushval[3] = v5;
						npush = 4;
					}else{
						pushtok[2] = t4;
						pushval[2] = v4;
						npush = 3;
					}
				}else{
					pushtok[0] = t2;
					pushval[0] = v2;
					pushtok[1] = t3;
					pushval[1] = v3;
					npush = 2;
				}
			}else if(!cmode && t == Ttypename && t2 == '(' && v.ltype.s != nil){
				/*
				 * The SAME `sigaction`-vs-`struct sigaction` collision
				 * just above, one level shallower: a BARE Ttypename -
				 * `t` ITSELF, not a lookahead past some OTHER type
				 * keyword - immediately followed by `'('`, with no
				 * preceding return-type keyword at all to have
				 * triggered this whole block otherwise (`Ttypename` is
				 * already one of this block's own trigger tokens, so
				 * this reuses that same entry point rather than a
				 * separate check elsewhere). Covers a plain CALL
				 * (`exit(foo(5, &f))`) and an implicit-`int`-return
				 * declarator alike - both reach here as a bare
				 * Ttypename token first.
				 *
				 * But UNLIKE the lookahead just above, this shape is
				 * genuinely ambiguous with a real, common C idiom this
				 * project's own `vardecl` grammar already handles on
				 * purpose: `Type (name) (arglist)` - redundant parens
				 * around a plain declarator name, protecting it from a
				 * same-named macro (lua.h's own `lua_CFunction
				 * (lua_atpanic) (...)`, a function whose RETURN type
				 * is itself a Ttypename immediately followed by `(`).
				 * Both shapes start identically: Ttypename '(' Tid ...
				 * - peeking a THIRD and FOURTH token disambiguates: the
				 * redundant-parens idiom has EXACTLY one bare Tid
				 * between the parens, i.e. `Tid` immediately followed
				 * by the CLOSING `)` (`(atpanic)`); a real call/
				 * declarator use of the colliding spelling instead
				 * always has something else there - either the very
				 * first token inside isn't a Tid at all (`foo(5, ...)`,
				 * `foo(&f)`), or it IS a Tid but is NOT immediately
				 * followed by `)` (`sigaction(sig, &sa, NULL)` - `sig`
				 * is a bare Tid, but the next token is `,`, not `)` -
				 * confirmed as a real miss by one token of lookahead
				 * too few, via lua.c's own real `sigaction(sig, &sa,
				 * NULL)` call, caught by the user's own `make clean &&
				 * make`). Only the EXACT `Tid ')'` pair leaves `t` as
				 * `Ttypename` unchanged (favoring the declaration
				 * reading, the idiom actually seen in real headers);
				 * anything else downgrades `t` itself to `Tid` here,
				 * same as before. Three tokens of pushback (`t2`/`t3`/
				 * `t4`) - the buffer was widened from 2 to 3 slots
				 * for exactly this.
				 */
				t3 = nextraw(&v3);
				if(t3 == '*'){
					/*
					 * `Type (*name)(arglist)` - a function-POINTER
					 * declarator whose RETURN type (`t`/`v`, already
					 * lexed as this same colliding Ttypename) happens
					 * to share its spelling with an existing tag -
					 * vix/'s own real trigger, unmodified vix (a real
					 * text editor): `vix_pipe()`'s own `ssize_t
					 * (*read_stdout)(void*, char*, size_t)` parameter
					 * (vix.h). A THIRD shape alongside the two this
					 * block already tells apart (`Type (name)
					 * (arglist)`'s redundant parens, and a genuine
					 * call/identifier use): unlike either of those,
					 * the token right after the opening `'('` here is
					 * neither `Tid` nor something call-shaped - it's
					 * `'*'`, which real C's own grammar only ever
					 * allows in exactly this one spot (`parl.y`'s own
					 * `vardecl: '(' indsp Tid arrayspec ')' '('
					 * arglist ')'` alternative, already built for a
					 * function-pointer declarator whose base type is
					 * an ordinary builtin keyword) - unambiguous with
					 * no further lookahead needed, same confidence as
					 * the `Tid ')'` case just below. `t`/`v`
					 * (`Ttypename`) stay exactly as first lexed;
					 * only `t2`/`t3` (the `'('`/`'*'` already
					 * consumed peeking ahead) need replaying.
					 */
					pushtok[0] = t2;
					pushval[0] = v2;
					pushtok[1] = t3;
					pushval[1] = v3;
					npush = 2;
				}else if(t3 == Tid){
					t4 = nextraw(&v4);
					if(t4 == ')'){
						pushtok[0] = t2;
						pushval[0] = v2;
						pushtok[1] = t3;
						pushval[1] = v3;
						pushtok[2] = t4;
						pushval[2] = v4;
						npush = 3;
					}else{
						YYSTYPE tv;

						tv = v;	/* keeps the token's position */
						tv.sym = v.ltype.s;
						pushtok[0] = t2;
						pushval[0] = v2;
						pushtok[1] = t3;
						pushval[1] = v3;
						pushtok[2] = t4;
						pushval[2] = v4;
						npush = 3;
						yylval = tv;
						return Tid;
					}
				}else{
					YYSTYPE tv;

					tv = v;	/* keeps the token's position */
					tv.sym = v.ltype.s;
					pushtok[0] = t2;
					pushval[0] = v2;
					pushtok[1] = t3;
					pushval[1] = v3;
					npush = 2;
					yylval = tv;
					return Tid;
				}
			}else if(!cmode && t == Ttypename && v.ltype.s != nil &&
			         ((lasttok == '&' && t2 == ')') ||
			          (Scope != 0 && t2 == '.'))){
				/*
				 * `localtime_r(&state, &tm)` - vix/'s own real, narrow
				 * trigger, unmodified (vix-cmds.c's own `struct tm tm;`
				 * local, whose variable name collides with its own
				 * struct's tag - Alef's unified namespace, same story
				 * as every other tag/ordinary collision in this file).
				 * A BARE Ttypename token - `t` itself - immediately
				 * preceded by `&` (`lasttok`) and immediately followed
				 * by `)` (`t2`) can only be a plain identifier
				 * reference: real C's own grammar never lets `&`
				 * (address-of) apply to a bare TYPE name at all, so
				 * `&Typename` is unambiguous, unlike a bare
				 * `Typename)` alone would be (`sizeof(U)`,
				 * tests/native/struct_tail_padding.l's own real,
				 * unmodified trigger for why THIS check specifically
				 * needs `lasttok=='&'`, not merely "not `struct`/
				 * `union`" - a typedef'd name inside a plain, unadorned
				 * `(...)`, sizeof's own case, is genuinely ambiguous
				 * with a colliding variable passed as a bare call
				 * argument by ONE token of lookahead alone).
				 *
				 * `Scope != 0 && t2 == '.'` - member access on a
				 * colliding local (`stat.st_mode = 5;`, vix/'s own
				 * real, unmodified SECOND trigger, vix-lua.c's own
				 * `struct stat stat = text_stat(file->text);`) -
				 * deliberately guarded on `Scope` (decl.c's own
				 * block-nesting depth, already visible here via
				 * globl.h - `enterblock()`/`leaveblock()`'s own mid-
				 * rule actions keep it current well ahead of any
				 * token this far into a function body) rather than
				 * accepting a bare `.` unconditionally: Alef's OWN
				 * native ADT method syntax (`Typename.method`,
				 * samples/11_adt.l's own real `Vec.init(Vec *v) {
				 * ... }`) is the identical lookahead shape, but ONLY
				 * ever appears at Scope 0 (a method DEFINITION is
				 * always its own top-level declaration, never nested
				 * inside another function's body) - `Scope != 0`
				 * rules it out exactly where it could ever actually
				 * occur, without narrowing the real, confirmed `.`
				 * trigger at all.
				 *
				 * Deliberately still NOT a bare `,`/`;` continuation
				 * either way - genuinely ambiguous with a real,
				 * legitimate type reference in a way neither `)` nor
				 * `.` are (this file's own `Point;` unnamed-`aggr`-
				 * member counter-example, `inaggrbody()`'s own note),
				 * and no real trigger has needed it yet. Reclassified
				 * one-shot, the same mechanism as every other
				 * collision in this file (the Sym's own `lexval` left
				 * untouched - `struct tm`/`struct stat` elsewhere in
				 * the same file still needs to lex as `Ttypename`).
				 */
				YYSTYPE tv;

				tv = v;	/* keeps the token's position */
				tv.sym = v.ltype.s;
				pushtok[0] = t2;
				pushval[0] = v2;
				npush = 1;
				yylval = tv;
				return Tid;
			}else{
				pushtok[0] = t2;
				pushval[0] = v2;
				npush = 1;
			}
		}
		yylval = v;
		return t;
	}

	t2 = nextraw(&v2);
	/*
	 * `struct tm *tm` ... `struct tm new;`: the parameter/variable
	 * `tm` demoted the tag's Sym to a plain Tid (C keeps tags and
	 * ordinary identifiers in separate namespaces; this table doesn't),
	 * but the Sym still carries the tag's real Type. Right after
	 * `struct`/`union` an identifier with a recorded type IS that tag -
	 * reclassify it (one-shot; lexval untouched) instead of taking the
	 * "fresh tag, forward-declare it" path below and clobbering it.
	 */
	if(!cmode && t2 == Tid && v2.sym != nil && v2.sym->ltype != nil) {
		mktypename(v2.sym, &v2);
		t2 = Ttypename;
	}
	if(t2 != Ttypename) {
		if(t2 == Tid) {
			t3 = nextraw(&v3);
			if(t3 == Tid || t3 == '*') {
				/*
				 * `struct Tag Alias` (Tid) or `struct Tag
				 * *name` (`*` - real C's everyday opaque-
				 * pointer-field/parameter/variable pattern,
				 * `struct CallInfo *i_ci;` and the like,
				 * never given a body anywhere in the file
				 * that uses it this way) - Tag forward-
				 * declared inline, right now, same as decl's
				 * own bare Taggregate/Tunion Tid ';' rule.
				 */
				Sym *s = v2.sym;

				s->lexval = Ttypename;
				s->ltype = abt(TXXX);
				s->ltype->sym = s;
				mktypename(s, &v2);

				pushtok[0] = t3;
				pushval[0] = v3;
				npush = 1;
				yylval = v2;
				return Ttypename;
			}
			if(t3 == '{') {
				/*
				 * `struct Tag { members } ...` where Tag is
				 * fresh - forward-declared right here too
				 * (same TXXX placeholder as the two cases
				 * above), but UNLIKE them, Taggregate/Tunion
				 * itself is NOT dropped: replaying the tag as
				 * Ttypename (instead of raw Tid) ahead of the
				 * `{` is all that's needed, since `ztag`
				 * (typespec's, and ztname's own mirror
				 * alternative in parl.y) already knows how to
				 * consume a Ttypename tag directly - this is
				 * what lets `typedef union Tag { members }
				 * Alias;` (real C's `typedef union Value {...}
				 * Value;`, lobject.h) parse via a NEW,
				 * unambiguous ztname alternative keyed on
				 * Ttypename (Tid right after Taggregate is
				 * what was genuinely ambiguous - see the
				 * second case's own port note - Ttypename
				 * there is not, nothing else in ztname's
				 * reachable states shifts on it). Changes
				 * nothing for the plain, non-typedef `struct
				 * Tag { members };` case (decl's own typespec
				 * path already accepted a Ttypename tag here
				 * too): buildtype()'s redeclaration check
				 * already exempts TXXX (see the file header),
				 * so pre-marking it here, redundantly re-marked
				 * moments later by typespec's own mark action,
				 * is harmless either way.
				 */
				Sym *s = v2.sym;

				s->lexval = Ttypename;
				s->ltype = abt(TXXX);
				s->ltype->sym = s;
				mktypename(s, &v2);

				pushtok[0] = Ttypename;
				pushval[0] = v2;
				pushtok[1] = t3;
				pushval[1] = v3;
				npush = 2;
				yylval = v;
				return t;
			}
			/* not two identifiers in a row, nor a body, after
			 * all - replay t2 then t3, in that order, before
			 * scanning more */
			pushtok[0] = t2;
			pushval[0] = v2;
			pushtok[1] = t3;
			pushval[1] = v3;
			npush = 2;
			yylval = v;
			return t;
		}
		pushtok[0] = t2;
		pushval[0] = v2;
		npush = 1;
		yylval = v;
		return t;
	}

	t3 = nextraw(&v3);
	if(t3 == '{') {
		pushtok[0] = t2;
		pushval[0] = v2;
		pushtok[1] = t3;
		pushval[1] = v3;
		npush = 2;
		yylval = v;
		return t;
	}

	/*
	 * `typedef struct Tag Tag;` (real C's `typedef struct CallInfo
	 * CallInfo;`, lstate.h) reached HERE rather than case 1's own
	 * same-shape handling above (`Taggregate Tid`/`*`, t2 still
	 * fresh Tid there) precisely because Tag was ALREADY a known
	 * Ttypename by the time this typedef is seen - a bare `struct
	 * Tag *field;` opaque-pointer reference earlier in the same
	 * file (lua.h's lua_Debug.i_ci, for CallInfo) already forward-
	 * declared it, so t2 (the tag occurrence right after
	 * Taggregate/Tunion) resolves straight to Ttypename instead of
	 * Tid, skipping case 1 entirely. t3 (the alias occurrence -
	 * same spelling, same Sym*) resolves to Ttypename too, for the
	 * exact same reason - but an alias binding needs a plain Tid
	 * (vardecl has no alternative that accepts a Ttypename; adding
	 * one reopens the ambiguity nextistid()'s own note in parl.y
	 * already explains). Unlike that WITH-BODY case, there's no
	 * parser action running between the tag and alias occurrences
	 * here to call nextistid() from, and it wouldn't help anyway:
	 * this token is about to be *replayed* from the pushback queue,
	 * not freshly resolved through numsym()'s dispatch (nextistid()
	 * only intercepts the latter) - so it's corrected right here,
	 * at the only point that ever sees both occurrences together.
	 */
	if(t3 == Ttypename && v3.ltype.s == v2.sym) {
		pushtok[0] = Tid;
		v3.sym = v2.sym;
		pushval[0] = v3;
		npush = 1;
		yylval = v2;
		return t2;
	}

	/*
	 * `int futimens(int, const struct timespec [2]);` - musl's own
	 * real <sys/stat.h> - an UNNAMED array function parameter (the
	 * same real gap `Tarraylb`/`Tarrayelb`'s own notes above cover in
	 * full) whose base type is a bare STRUCT TAG REFERENCE, not a
	 * scalar keyword or a typedef name. Confirmed with gdb (a real
	 * token-by-token trace, not by inspection) to be a genuinely
	 * SEPARATE call site: this whole function - not the `t == Ttypename
	 * || t == Tlint || ...` block further up in yylex_() - is what
	 * decides `struct Tag`'s own fate when Tag is ALREADY a known type
	 * (`t2 == Ttypename` at the top of this same function): a bare
	 * reference collapses `Taggregate`+`Ttypename` down to just
	 * `Ttypename`, returned right here, with `t3` (whatever comes
	 * right after the tag - `*`, a name, or - this exact gap - `[`)
	 * queued for the NEXT call. That NEXT call retrieves `t3` through
	 * `yylex_()`'s own `npush > 0` fast path at the very top of the
	 * function, which returns immediately WITHOUT ever reaching the
	 * `t == Ttypename || ...` block below - so a `[` sitting in `t3`
	 * here needed its OWN copy of the exact same disambiguation, not a
	 * shared one: by the time execution ever reaches that later block,
	 * this specific `[` has already left the building.
	 */
	if(t3 == '['){
		t4 = nextraw(&v4);
		if(t4 == Tconst || (cmode && t4 == Tid)){
			pushtok[0] = Tarraylb;
			pushval[0] = v3;
		}else if(t4 == ']'){
			pushtok[0] = Tarrayelb;
			pushval[0] = v3;
		}else{
			pushtok[0] = t3;
			pushval[0] = v3;
		}
		pushtok[1] = t4;
		pushval[1] = v4;
		npush = 2;
		yylval = v2;
		return t2;
	}

	pushtok[0] = t3;
	pushval[0] = v3;
	npush = 1;
	yylval = v2;
	return t2;
}

/*
 * Thin wrapper around the real scanner (yylex_(), just above, renamed
 * from this function's own original name to make room for it) - its
 * only job is keeping `lasttok` (this file's own note by pushtok[]'s
 * declaration) in sync with whatever token bison's parser actually
 * receives, from ONE single choke point covering every one of
 * yylex_()'s own many internal `return` statements (the pushback
 * replay near its top included) rather than risking missing one by
 * threading the same bookkeeping through each by hand.
 */
static int yylex1(void);

/* The next token, its position the parser's location for it (parl.y). */
int
yylex(void)
{
	int t;

	t = yylex1();
	yylloc.first_line = yylval.srcline;
	yylloc.first_column = yylloc.last_column = yylval.srccol;
	yylloc.last_line = 1;	/* a token */
	return t;
}

static int
yylex1(void)
{
	int t;

	t = yylex_();
	/*
	 * C `typeof`/`__typeof__` (GNU, C23). In C, `typeof` is not Alef's
	 * typeof-switch. Only the exact file-scope shape `__typeof(old) new;`
	 * keeps going to aliasdecl() (musl's weak_alias); everything else is
	 * Ttypeofx, the general `typeof(expr | type)` type specifier.
	 */
	if(cmode && t == Ttypeof)
		t = Tgnutypeof;
	/*
	 * `typedef const struct {...} T;` (gcc's own atomic_flag is `typedef
	 * _Atomic struct`): ztname has no qualified aggregate form, so the
	 * qualifiers go to typedefqual (parl.y applies them to the typedef).
	 */
	if(cmode && t == Tnewtype && npush == 0) {
		int k, n, q, tk[8];
		YYSTYPE v, vk[8];

		v = yylval;
		q = 0;
		for(n = 0; n < 6; n++) {
			tk[n] = yylex_();
			vk[n] = yylval;
			if(tk[n] != Tcqual)
				break;
			q |= vk[n].ival;
		}
		if(n < 6)
			n++;
		if(n > 1 && (tk[n-1] == Taggregate || tk[n-1] == Tunion)) {
			typedefqual = q;
			tk[0] = tk[n-1];
			vk[0] = vk[n-1];
			n = 1;
		}
		for(k = npush - 1; k >= 0; k--) {
			pushtok[k + n] = pushtok[k];
			pushval[k + n] = pushval[k];
		}
		for(k = 0; k < n; k++) {
			pushtok[k] = tk[k];
			pushval[k] = vk[k];
		}
		npush += n;
		yylval = v;
	}
	/* `unsigned __int128` / `signed __int128`: one type name (decl.c) */
	if(cmode && (t == Tcunsigned || t == Tcsigned)) {
		int k, t1, uns;
		YYSTYPE v, v1;
		Sym *s;

		v = yylval;
		uns = t == Tcunsigned;
		t1 = yylex_();
		v1 = yylval;
		/* `(unsigned __int128)`: the peek before ')' may make it a Tid */
		if((t1 == Ttypename && v1.ltype.s != nil && strcmp(v1.ltype.s->name, "__int128") == 0) ||
		   (t1 == Tid && v1.sym != nil && strcmp(v1.sym->name, "__int128") == 0)) {
			s = t1 == Tid ? v1.sym : v1.ltype.s;
			yylval.ltype.s = s;
			yylval.ltype.t = int128type(uns);
			return Ttypename;
		}
		for(k = npush - 1; k >= 0; k--) {
			pushtok[k + 1] = pushtok[k];
			pushval[k + 1] = pushval[k];
		}
		pushtok[0] = t1;
		pushval[0] = v1;
		npush++;
		yylval = v;
	}
	/*
	 * C11 `_Atomic(T)`, the type specifier: read as `_Atomic typeof(T)`,
	 * so T stays whole (`_Atomic(int*)` is an atomic pointer).
	 */
	if(t == Tcqual && yylval.ival == Qatomic && npush == 0) {
		int k, n, t1;
		YYSTYPE v, v1;

		v = yylval;
		t1 = yylex_();
		v1 = yylval;
		n = t1 == '(' ? 2 : 1;
		/* ahead of whatever yylex_() itself left pending */
		for(k = npush - 1; k >= 0; k--) {
			pushtok[k + n] = pushtok[k];
			pushval[k + n] = pushval[k];
		}
		pushtok[0] = n == 2 ? Ttypeofx : t1;
		pushval[0] = v1;
		pushtok[n - 1] = t1;
		pushval[n - 1] = v1;
		npush += n;
		yylval = v;
	}
	if(t == Tgnutypeof && npush == 0) {
		int k, n, tk[5];
		YYSTYPE v, vk[5];

		v = yylval;
		for(n = 0; n < 5; n++) {
			tk[n] = yylex_();
			vk[n] = yylval;
			if(tk[n] == Eof || tk[n] == ';' || tk[n] == '{')
				break;
		}
		if(n < 5)
			n++;
		/* yylex_() may itself have left lookahead pending in pushtok[]:
		 * it follows the n tokens read here */
		for(k = npush - 1; k >= 0; k--) {
			pushtok[k + n] = pushtok[k];
			pushval[k + n] = pushval[k];
		}
		for(k = 0; k < n; k++) {
			pushtok[k] = tk[k];
			pushval[k] = vk[k];
		}
		npush += n;
		yylval = v;
		if(!(Scope == 0 && n == 5 && tk[0] == '(' && tk[1] == Tid && tk[2] == ')' &&
		     tk[3] == Tid && tk[4] == ';'))
			t = Ttypeofx;
	}
	/*
	 * `raise(SIGABRT)` - ISO C's raise() function. Alef's own statement is
	 * `raise [NAME];`, never followed by `(`, so a `raise` directly before
	 * `(` is a plain identifier.
	 */
	if(t == Traise && npush == 0) {
		int t1;
		YYSTYPE v, v1;

		v = yylval;
		t1 = yylex_();
		v1 = yylval;
		pushtok[0] = t1;
		pushval[0] = v1;
		npush = 1;
		yylval = v;
		if(t1 == '(')
			t = Tid;
	}
	/*
	 * `register long r10 __asm__("r10") = a4;` - GCC's local register
	 * variable: the `__asm__("reg")` right after a declarator's name is
	 * an asm LABEL, not the start of an asm statement. Consumed here
	 * (the same lookahead-skipping technique as __attribute__), the
	 * register name kept in gnureg for applyasmreg() (decl.c) to pin
	 * the variable with, which asmlower() (native.c) then honors.
	 */
	if(t == Tasm && lasttok == Tid) {
		int t1, t2, t3;
		YYSTYPE v1, v2, v3;
		String *s;

		t1 = yylex_();
		v1 = yylval;
		t2 = yylex_();
		v2 = yylval;
		if(t1 == '(' && t2 == Tstring) {
			s = v2.string;
			t3 = yylex_();
			v3 = yylval;
			if(t3 == ')' && s->len < (int)sizeof gnureg) {
				memmove(gnureg, s->string, s->len);
				gnureg[s->len] = 0;
				t = yylex_();
			}else{
				/* This is an asm statement, so restore its operands. */
				pushtok[0] = t1;
				pushval[0] = v1;
				pushtok[1] = t2;
				pushval[1] = v2;
				pushtok[2] = t3;
				pushval[2] = v3;
				npush = 3;
			}
		}else{
			pushtok[0] = t1;
			pushval[0] = v1;
			pushtok[1] = t2;
			pushval[1] = v2;
			npush = 2;
		}
	}
	/*
	 * `aggrdepth`'s own note (by its declaration, further up) - see
	 * that comment for why this exists at all. Deliberately kept
	 * HERE, in this thin wrapper, rather than inside yylex_() itself
	 * (where the very first version of this lived) - confirmed the
	 * hard way: yylex_() has more than one internal `return`, and
	 * `{`/`}` can each reach the parser through EITHER the fresh-scan
	 * path OR the pushtok[]/pushval[] replay path at yylex_()'s own
	 * top (a fresh tag immediately followed by `'{'` - `struct Foo
	 * {` - turned out to take exactly that replay path: `Foo`'s own
	 * lookahead machinery, deciding what Foo itself means, pushes the
	 * `'{'` that follows it back onto the queue while it's at it) -
	 * putting this check inside yylex_() itself silently missed every
	 * `'{'`/`'}'` that came back out through that second path. This
	 * wrapper is the one place both paths already provably converge
	 * (it's the whole reason `lasttok`/`lasttok2` themselves live
	 * here and not there too).
	 *
	 * `bracedepth < nelem(bracekind)` guards the fixed-size stack the
	 * same way every other such array in this file already relies on
	 * real input never nesting that deep; silently not tracking any
	 * deeper than that only ever loosens, never tightens, the one
	 * `applyarray()` check this feeds (type3.c's own note).
	 */
	if(t == '{') {
		if(bracedepth < (int)(sizeof(bracekind)/sizeof(bracekind[0]))) {
			int isaggr;

			isaggr = lasttok == Taggregate || lasttok == Tunion ||
			         ((lasttok == Tid || lasttok == Ttypename) &&
			          (lasttok2 == Taggregate || lasttok2 == Tunion));
			bracekind[bracedepth] = isaggr;
			if(isaggr)
				aggrdepth++;
		}
		bracedepth++;
	} else if(t == '}') {
		if(bracedepth > 0) {
			bracedepth--;
			if(bracedepth < (int)(sizeof(bracekind)/sizeof(bracekind[0])) && bracekind[bracedepth])
				aggrdepth--;
		}
	}
	/*
	 * C99 designator chains, `{ .a.b[2].c = v }`: a `.` right after the
	 * first `.name` (or after a `]`) is the chain's own separator, NOT the
	 * start of Alef's native `.Type.member` expression (which the grammar
	 * would otherwise have to guess at with one token of lookahead) -
	 * reported as Tdot2. Only while inside a designator: it starts at a
	 * `.` that follows `{` or `,` and ends at the `=` (or the next
	 * `,`/`}`/`;`); `[...]` inside it is skipped over by nesting depth.
	 *
	 * C varargs `...` also writes `.` right after `,` (`int f(int,
	 * ...)` / `(int(*)(int,...))p`). That must NOT enter designator
	 * mode: otherwise indesig stays set through the closing `)` and a
	 * later real member access (`aSyscall[7].pCurrent`, `s.x`) is
	 * rewritten to Tdot2 and fails to parse.
	 */
	if(t == '.' && (lasttok == '{' || lasttok == ',')) {
		int c1, c2;

		c1 = Bgetc(bin);
		c2 = Bgetc(bin);
		if(c1 == '.' && c2 == '.') {
			Bungetc(bin);
			Bungetc(bin);
			/* ellipsis: leave indesig alone */
		} else {
			if(c2 >= 0)
				Bungetc(bin);
			if(c1 >= 0)
				Bungetc(bin);
			indesig = 1;
			desigbr = 0;
		}
	} else if(indesig) {
		if(t == '[')
			desigbr++;
		else if(t == ']')
			desigbr--;
		else if(t == '.' && desigbr == 0 && (lasttok == Tid || lasttok == ']'))
			t = Tdot2;
		else if(t == '=' || t == ',' || t == '}' || t == ';' || t == ')' || t == Tvasgn)
			indesig = 0;
	}
	if(t == '}')
		bracegen = aggrgen;
	lasttok2 = lasttok;
	lasttok = t;
	return t;
}

static Sym *hash[Hashsize];

Sym *
enter(char *name, int type)
{
	Sym *s;
	ulong h;
	char *p;

	s = lookup(name);
	if(s != nil)
		return s;

	h = 0;
	for(p = name; *p; p++)
		h = h*3 + *p;
	h %= Hashsize;

	s = malloc(sizeof(Sym));
	memset(s, 0, sizeof(Sym));
	s->name = strdup(name);
	s->lexval = type;
	s->hash = hash[h];
	hash[h] = s;
	return s;
}

static Sym *taghash[Hashsize];

/*
 * entertag(): the C tag namespace (`struct Tag`/`union Tag`/`enum
 * Tag`), kept apart from enter()'s ordinary-identifier table so a tag
 * and a function/variable/typedef of the same spelling (`struct stat`
 * and stat(2)) are two distinct Syms. With csymtab each scope can bind
 * its own Sym for the same spelling; a definition at an inner scope
 * (see c_tag_start_def) allocates a fresh Sym so the outer tag is
 * hidden rather than diagnosed as a redeclaration. Tags are always
 * plain Tid until their declaration marks them Ttypename. Only used
 * for `.c` sources; Alef (`.l`) keeps its single unified namespace.
 */
Sym *
entertag(char *name)
{
	Sym *s;
	Symbind *b;
	ulong h;
	char *p;

	if(csymtab){
		b = symtab_lookup(csymtab, name, NsTag);
		if(b && b->decl)
			return (Sym*)b->decl;

		h = 0;
		for(p = name; *p; p++)
			h = h*3 + *p;
		h %= Hashsize;

		s = malloc(sizeof(Sym));
		memset(s, 0, sizeof(Sym));
		s->name = strdup(name);
		s->lexval = Tid;
		s->hash = taghash[h];
		taghash[h] = s;
		symtab_insert(csymtab, name, NsTag, BkTag, s);
		return s;
	}

	h = 0;
	for(p = name; *p; p++)
		h = h*3 + *p;
	h %= Hashsize;

	for(s = taghash[h]; s; s = s->hash)
		if(strcmp(name, s->name) == 0)
			return s;

	s = malloc(sizeof(Sym));
	memset(s, 0, sizeof(Sym));
	s->name = strdup(name);
	s->lexval = Tid;
	s->hash = taghash[h];
	taghash[h] = s;
	return s;
}

/*
 * Ensure `s` is the current scope's tag Sym for a definition or forward
 * declaration. If the visible binding is from an outer scope, allocate a
 * fresh Sym and bind it here so the outer tag is hidden.
 */
Sym *
c_tag_scope_def(Sym *s)
{
	Sym *neu;
	Symbind *b;
	ulong h;
	char *p;

	if(!cmode || csymtab == 0 || s == 0)
		return s;
	b = symtab_lookup(csymtab, s->name, NsTag);
	if(b && b->scope == csymtab->depth && (Sym*)b->decl == s)
		return s;

	h = 0;
	for(p = s->name; *p; p++)
		h = h*3 + (unsigned)*p;
	h %= Hashsize;

	neu = malloc(sizeof(Sym));
	memset(neu, 0, sizeof(*neu));
	neu->name = strdup(s->name);
	neu->lexval = Tid;
	neu->hash = taghash[h];
	taghash[h] = neu;
	symtab_insert(csymtab, neu->name, NsTag, BkTag, neu);
	return neu;
}

void
c_tag_start_def(Node *tag)
{
	if(tag == 0 || tag->sym == 0)
		return;
	tag->sym = c_tag_scope_def(tag->sym);
}

Sym *
lookup(char *name)
{
	Sym *s;
	ulong h;
	char *p;

	h = 0;
	for(p = name; *p; p++)
		h = h*3 + *p;
	h %= Hashsize;

	for(s = hash[h]; s; s = s->hash)
		if(strcmp(name, s->name) == 0)
			return s;
	return 0;
}

Sym*
ltytosym(Type *t)
{
	int i;
	Sym *p;

	p = t->tag;
	if(p && p->ltype && typecmp(p->ltype, t, 5))
		return p;

	for(i = 0; i < Hashsize; i++) {
		for(p = hash[i]; p; p = p->hash)
			if(typecmp(p->ltype, t, 5))
				return p;
		for(p = taghash[i]; p; p = p->hash)
			if(typecmp(p->ltype, t, 5))
				return p;
	}
	return ZeroS;
}

/*
 * The files absolute line l is in, outermost first: a[0..n) (n may pass
 * HISTSZ, the levels past it not kept). History algorithm from kens
 * compiler.
 */
typedef struct
{
	Hist*	incl;	/* start of this include file */
	long	idel;	/* delta line number to apply to include */
	Hist*	line;	/* start of this #line directive */
	long	ldel;	/* delta line number to apply to #line */
} Histlevel;

static int
histlevels(long l, Histlevel a[HISTSZ])
{
	Hist *h;
	long d;
	int n;

	/*
	 * `a[]`'s own `.ldel`/`.idel` are ONLY ever assigned inside the
	 * "#line directive, not #pragma" branch below, for whatever
	 * nesting depth `n` happens to be at that exact moment - a real,
	 * confirmed gap this session found self-hosting this project's
	 * own compiler through itself (Makefile.alef): a nesting level
	 * that gets pushed (a real `#include`/preamble frame entered) and
	 * then IMMEDIATELY pushed past again (another frame entered
	 * before cpp ever emits a plain `#line` update while still AT
	 * that depth - genuinely the common case for the synthetic
	 * `<built-in>`/`<command-line>` preamble frames real system cpp
	 * always emits first) leaves that level's `.ldel`/`.idel` as
	 * indeterminate stack garbage forever, since nothing else in this
	 * function ever revisits it - `%L`'s own real trigger,
	 * unmodified: `build/y.tab.c:1108: /usr/include/stdc-predef.h:1:
	 * <built-in>:-93978190736876: ...` (this exact three-frame tail,
	 * `<built-in>` and two outer `y.tab.c` frames, reading raw
	 * uninitialized stack bytes as a `long` line delta). Zeroing the
	 * whole array up front - not just the two fields at fault, for
	 * the same reason every other field here is trusted to start at
	 * a well-defined value - turns an ungrown level's line number
	 * into a merely UNHELPFUL 0-relative one (still not the real
	 * line inside that never-adjusted frame - the deeper fix, giving
	 * `preprocessor()` real GNU linemarker push/pop tracking instead
	 * of collapsing every transition after the initial synthetic
	 * preamble into flat same-depth adjustments, is a separate,
	 * substantially bigger change) instead of a genuinely impossible
	 * one - the one guarantee a compiler diagnostic must never break.
	 */
	memset(a, 0, HISTSZ * sizeof a[0]);

	n = 0;
	for(h = hist; h != H; h = h->link) {
		if(h->offset == -1)
			continue;
		if(l < h->line)
			break;
		if(h->name) {
			if(h->offset != 0) {
				/* #line directive, not #pragma */
				if(n > 0 && n < HISTSZ && h->offset >= 0) {
					a[n-1].line = h;
					a[n-1].ldel = h->line - h->offset + 1;
				}
			} else {
				if(n < HISTSZ) {	/* beginning of file */
					a[n].incl = h;
					a[n].idel = h->line;
					a[n].line = 0;
				}
				n++;
			}
			continue;
		}
		n--;
		if(n > 0 && n < HISTSZ) {
			d = h->line - a[n].incl->line;
			a[n-1].ldel += d;
			a[n-1].idel += d;
		}
	}
	return n;
}

/*
 * The line of src (the unit's own source, as given to the preprocessor)
 * that absolute line l is, or 0 when l is in another file: the debugging
 * line tables (-g) name only that file.
 */
long
unitline(long l, const char *src)
{
	Histlevel a[HISTSZ];
	Hist *h;
	int n;

	if(l <= 0 || src == nil)
		return 0;
	n = histlevels(l, a);
	if(n <= 0 || n > HISTSZ)
		return 0;
	h = a[n-1].line ? a[n-1].line : a[n-1].incl;
	if(h == H || h->name == nil || strcmp(h->name, src) != 0)
		return 0;
	return l - a[n-1].ldel + 1;
}

int
Lconv(Fmt *f)
{
	char str[Strsize], s[Strsize];
	Histlevel a[HISTSZ];
	long l;
	int i, n;

	l = va_arg(f->args, long);
	n = histlevels(l, a);
	if(n > HISTSZ)
		n = HISTSZ;
	str[0] = 0;
	for(i=n-1; i>=0; i--) {
		if(i != n-1)
			strcat(str, " ");
		/*
		 * a[i].line can still be nil here: it's only ever set by a
		 * `#line`-equivalent history entry (above), and a location
		 * that falls inside a file's very first line, before cpp
		 * has emitted one, never gets that entry. The original
		 * Plan9 source dereferenced it unconditionally (verbatim
		 * above); on this port that's a real, reachable crash - any
		 * parse error early enough in a file reports it through
		 * this same %L conversion (see yyerror()/diag() in main.c).
		 * Fall back to a[i].incl (the enclosing file's own history
		 * entry, always set) rather than change what a well-formed
		 * location string looks like.
		 */
		sprint(s, "%s:%ld:", (a[i].line ? a[i].line : a[i].incl)->name,
			l-a[i].ldel+1);
		if(strlen(s)+strlen(str) >= Strsize-10)
			break;
		strcat(str, s);
		l = a[i].incl->line - 1;	
	}

	if(n == 0)
		strcat(str, "<eof> ");

	n = strlen(wd);
	if(strncmp(str, wd, n) != 0)
		n = 0;

	fmtstrcpy(f, str+n);
	return 0 /* sizeof(l) */;
}

void
linehist(char *f, int offset)
{
	Hist *h;

	if(opt('p')) {
		if(f) {
			if(offset)
				print("%4ld: %s (#line %d)\n", line, f, offset);
			else
				print("%4ld: %s\n", line, f);
		} else
			print("%4ld: <pop>\n", line);
	}

	/*
	 * overwrite the last #line directive if
	 * no alloc has happened since the last one
	 */
	if(newflag == 0 && ehist != H && offset != 0 && ehist->offset != 0)
		if(f && ehist->name && strcmp(f, ehist->name) == 0) {
			ehist->line = line;
			ehist->offset = offset;
			return;
		}
	newflag = 0;

	h = malloc(sizeof(Hist));
	h->name = f;
	h->line = line;
	h->offset = offset;
	h->link = H;
	if(ehist == H) {
		hist = h;
		ehist = h;
		return;
	}
	ehist->link = h;
	ehist = h;
}

void
umap(char *s)
{
	s = strchr(s, '_');
	if(s == 0)
		return;
	if(s[-1] == '\0' || s[1] == '\0')
		return;
	if(!isalnum(s[-1]) || !isalnum(s[1]))
		return;

	*s = '.';
}
