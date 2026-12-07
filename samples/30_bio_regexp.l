/*
 * The Alef libraries (users_guide.md, "Alef Libraries"). Most of the
 * system library mirrors the C one; buffered I/O is the exception:
 * <bio.h>'s Biobuf is an abstract data type, so `Bgetc(b)` is spelled
 * `b->getc()` (the C-style names are there too). <regexp.h> is the
 * regular expression library: regcomp compiles, regexec matches and
 * fills an array of Resub (sp/ep: start and end of the whole match,
 * then of each parenthesized subexpression), regsub substitutes \n
 * and & in a template. Compile errors are reported through regerror,
 * which the program supplies.
 *
 * Below: write a small log file through a Biobuf, read it back a line
 * at a time, and pick each line apart with a regular expression.
 */
#include <alef.h>
#include <bio.h>
#include <regexp.h>
#include <unistd.h>

byte	lasterr[128];

void
regerror(byte *msg)
{
	snprint(lasterr, sizeof lasterr, "%s", msg);
}

void
main(void)
{
	Biobuf *b, out;
	Reprog *re;
	Resub m[3];
	byte *path, *line, sub[64];
	int n, nline;

	path = "/tmp/alef-sample-30.log";
	b = Bopen(path, OWRITE|OTRUNC);
	if(b == nil)
		fatal("can't create %s", path);
	b->print("user=ken uid=%d\n", 1);
	b->print("user=rob uid=%d\n", 2);
	b->write("garbage line\n", 13);
	Bprint(b, "user=%s uid=%d\n", "dmr", 3);	/* C-style spelling */
	b->term();

	re = regcomp("^user=([a-z]+) uid=([0-9]+)$");
	if(re == nil)
		fatal("regcomp: %s", lasterr);

	b = Bopen(path, OREAD);
	nline = 0;
	while((line = b->rdline('\n')) != nil) {
		nline++;
		n = b->linelen();
		line[n-1] = 0;		/* the newline becomes a NUL */
		m[0].sp = m[0].ep = nil;
		if(regexec(re, line, m, 3) == 0) {
			print("%d: no match: %s\n", nline, line);
			continue;
		}
		regsub("\\1 has uid \\2", sub, m, 3);
		print("%d: %s [%.*s]\n", nline, sub, (int)(m[1].ep - m[1].sp), m[1].sp);
	}
	print("read %d lines, offset %d\n", nline, (int)b->offset());
	b->term();
	unlink(path);

	if(regcomp("a(b") == nil)
		print("bad pattern: %s\n", lasterr);

	/* a Biobuf over an existing descriptor: standard output */
	out.init(1, OWRITE);
	out.print("via Biobuf on fd %d\n", out.fildes());
	out.flush();
}
