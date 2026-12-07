/*
 * Front-end test harness, shared by the tests/unit/test_<file>.c of the
 * front end (lex, parl, decl, type, type2, type3, init, func, pack).
 *
 * fe_run() runs the real front end - lexer, parser, declarations, type
 * checking, the C99 emitter it drives as each function ends - over an
 * Alef (or C) source held in memory, and reports the diagnostics it
 * produced. The front end keeps its state in globals and was built to
 * compile one file per process, so each run happens in a forked child;
 * an optional inspect() callback runs in that child after the parse,
 * to look at the state it left (types, sizes, signatures), and writes
 * what it finds with fe_say(). No preprocessor: sources are plain.
 *
 * Link as the other front-end tests do (the Makefile's test_% rule):
 * main.c is not in libalefcc.a, so diag()/warn()/fatal()/yyerror()
 * are defined here.
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parl.h"
#define Extern extern
#include "globl.h"
#include "y.tab.h"

int	main(void);	/* p9main, by libc.h's #define: keep -Wmissing-prototypes quiet */


static int fe_out = -1;		/* child: pipe to the parent */

/* child: one line of output for the parent */
static void
fe_say(char *fmt, ...)
{
	char buf[1024];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprint(buf, sizeof buf - 1, fmt, ap);
	va_end(ap);
	buf[n++] = '\n';
	if(fe_out >= 0)
		write(fe_out, buf, n);
}

void
diag(Node *n, char *fmt, ...)
{
	char buf[512];
	va_list ap;

	USED(n);
	va_start(ap, fmt);
	vsnprint(buf, sizeof buf, fmt, ap);
	va_end(ap);
	nerr++;
	fe_say("diag: %s", buf);
}

void
warn(Node *n, char *fmt, ...)
{
	char buf[512];
	va_list ap;

	USED(n);
	va_start(ap, fmt);
	vsnprint(buf, sizeof buf, fmt, ap);
	va_end(ap);
	fe_say("warn: %s", buf);
}

void
yyerror(const CompilationContext *context, char *fmt, ...)
{
	char buf[512];
	va_list ap;

	USED(context);
	va_start(ap, fmt);
	vsnprint(buf, sizeof buf, fmt, ap);
	va_end(ap);
	nerr++;
	fe_say("diag: %s", buf);
}

void
fatal(char *fmt, ...)
{
	char buf[512];
	va_list ap;

	va_start(ap, fmt);
	vsnprint(buf, sizeof buf, fmt, ap);
	va_end(ap);
	fe_say("fatal: %s", buf);
	_exits("fatal");
}

typedef struct {
	int	diags;		/* diag/yyerror lines */
	int	warns;
	int	fatal;		/* the front end gave up (fatal() or a crash) */
	char	text[16384];	/* everything the child said */
} Ferun;

/*
 * Run the front end over src (cm: parse as C, not Alef); fill r.
 * inspect, if not nil, runs in the child after yyparse().
 */
static void
fe_run(char *src, int cm, void (*inspect)(void), Ferun *r)
{
	int p[2], pid, n;
	size_t used;
	Waitmsg *w;
	CompilationContext context;
	char path[64];
	FILE *f;
	char *l;

	memset(r, 0, sizeof *r);
	if(pipe(p) != 0) {
		r->fatal = 1;
		return;
	}
	fflush(stdout);
	pid = fork();
	if(pid == 0) {
		close(p[0]);
		fe_out = p[1];
		snprintf(path, sizeof path, "/tmp/alef-fe-%d.%s", getpid(), cm ? "c" : "l");
		f = fopen(path, "w");
		fputs(src, f);
		fclose(f);
		bin = Bopen(path, OREAD);
		if(bin == nil)
			_exits("open");
		fmtinstall('T', typeconv);
		fmtinstall('V', typeconv);
		fmtinstall('t', tconv);
		fmtinstall('N', nodeconv);
		fmtinstall('P', protoconv);
		fmtinstall('L', Lconv);
		fmtinstall('m', Lconv);
		cmode = cm;
		kinit();
		memset(&context, 0, sizeof context);	/* no backend: the C99 emitter */
		context.target = target_find("amd64-linux");
		context.target_info = target_data_model(context.target);
		typeinit(&context);
		outinit();
		file = path;
		line = 1;
		linehist(path, 0);
		if(cmode)
			int128init();
		yyparse(&context);
		/* finish the file as the compiler does: global initializers
		 * are checked when the data is laid down (gendata) */
		if(nerr == 0) {
			char out[64];

			snprintf(out, sizeof out, "/tmp/alef-fe-%d.out.c", getpid());
			objfile(&context, out);
			remove(out);
		}
		if(inspect != nil)
			inspect();
		fe_say("end");
		remove(path);
		exit(0);	/* not _exits(): a coverage build writes its counts at exit */
	}
	close(p[1]);
	used = 0;
	while(used < sizeof r->text - 1 && (n = read(p[0], r->text + used, sizeof r->text - 1 - used)) > 0)
		used += n;
	r->text[used] = 0;
	close(p[0]);
	w = waitfor(pid);
	if(w == nil || w->msg[0] != 0)
		r->fatal = 1;
	free(w);
	for(l = r->text; (l = strstr(l, "diag: ")) != NULL; l++)
		r->diags++;
	for(l = r->text; (l = strstr(l, "warn: ")) != NULL; l++)
		r->warns++;
}

/*
 * Lex src (no parse) in a child: the token codes, one per line as
 * "tok <code> <ival>", into r->text; ival is the value of a Tconst
 * (or the character of a single-character token).
 */
static void
fe_lex(char *src, Ferun *r)
{
	int p[2], pid, n, t;
	size_t used;
	Waitmsg *w;
	CompilationContext context;
	char path[64];
	FILE *f;

	memset(r, 0, sizeof *r);
	if(pipe(p) != 0) {
		r->fatal = 1;
		return;
	}
	fflush(stdout);
	pid = fork();
	if(pid == 0) {
		close(p[0]);
		fe_out = p[1];
		snprintf(path, sizeof path, "/tmp/alef-fe-%d.l", getpid());
		f = fopen(path, "w");
		fputs(src, f);
		fclose(f);
		bin = Bopen(path, OREAD);
		fmtinstall('T', typeconv);
		fmtinstall('L', Lconv);
		kinit();
		memset(&context, 0, sizeof context);
		context.target = target_find("amd64-linux");
		context.target_info = target_data_model(context.target);
		typeinit(&context);
		outinit();
		file = path;
		line = 1;
		linehist(path, 0);
		while((t = yylex()) > 0)
			fe_say("tok %d %lud", t, t == Tconst ? yylval.ival : (ulong)t);
		fe_say("line %d", line);
		fe_say("end");
		remove(path);
		exit(0);
	}
	close(p[1]);
	used = 0;
	while(used < sizeof r->text - 1 && (n = read(p[0], r->text + used, sizeof r->text - 1 - used)) > 0)
		used += n;
	r->text[used] = 0;
	close(p[0]);
	w = waitfor(pid);
	if(w == nil || w->msg[0] != 0)
		r->fatal = 1;
	free(w);
}

/* ---- checks ---- */

static int checks, failures;

static void
ck(int cond, char *what)
{
	checks++;
	if(!cond) {
		failures++;
		fprintf(stderr, "FAIL: %s\n", what);
	}
}

/* src must be accepted: no diagnostic, no crash */
static void
accepts(char *src, char *what)
{
	Ferun r;

	fe_run(src, 0, nil, &r);
	ck(r.diags == 0 && !r.fatal, what);
	if(r.diags != 0 || r.fatal)
		fprintf(stderr, "    %s", r.text);
}

/* src must be refused with a diagnostic mentioning `needle` */
static void
refuses(char *src, char *needle, char *what)
{
	Ferun r;

	fe_run(src, 0, nil, &r);
	ck(r.diags > 0 && !r.fatal && (needle == nil || strstr(r.text, needle) != NULL), what);
	if(!(r.diags > 0 && !r.fatal && (needle == nil || strstr(r.text, needle) != NULL)))
		fprintf(stderr, "    got: %s", r.text);
}

/* inspect's output must contain `want` */
static void
reports(char *src, void (*inspect)(void), char *want, char *what)
{
	Ferun r;

	fe_run(src, 0, inspect, &r);
	ck(!r.fatal && strstr(r.text, want) != NULL, what);
	if(r.fatal || strstr(r.text, want) == NULL)
		fprintf(stderr, "    want \"%s\", got: %s", want, r.text);
}

static int
fe_done(char *name)
{
	if(0)		/* not every test uses every helper */
		reports(nil, nil, nil, nil), fe_lex(nil, nil);
	printf("%s: %d checks, %d failed\n", name, checks, failures);
	fflush(stdout);
	/* the fmt main() ends in exits("main"): a status only exits() sets */
	exits(failures != 0 ? "test failures" : nil);
}
