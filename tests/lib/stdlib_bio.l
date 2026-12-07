/*
 * <bio.h>: write a file with the method style, read it back with the
 * C style (and vice versa): putc/print/putrune/write, rdline/linelen,
 * getc/ungetc, getrune, read, seek/offset.
 */
#include <alef.h>
#include <bio.h>
#include <unistd.h>

void
main(void)
{
	Biobuf *b, out;
	byte *path, *line, buf[8];
	int c, n, fd;

	path = "/tmp/alef-bio-test.txt";
	b = Bopen(path, OWRITE|OTRUNC);
	if(b == nil){
		print("Bopen write failed\n");
		exits("open");
	}
	b->print("line %d\n", 1);
	b->putc('x');
	b->putrune(0xe7);
	b->putc('\n');
	b->write("third\n", 6);
	Bprint(b, "last %s\n", "one");
	print("offset after write %d\n", (int)b->offset());
	b->term();

	b = Bopen(path, OREAD);
	line = Brdline(b, '\n');
	print("rdline [%.*s] len %d\n", Blinelen(b)-1, line, Blinelen(b));
	c = b->getc();
	b->ungetc();
	n = Bgetc(b);			/* one call per statement: argument order is unspecified */
	print("getc %c again %c", c, n);
	print(" rune %x\n", b->getrune());
	b->getc();			/* newline */
	n = b->read(buf, 5);
	buf[n] = 0;
	print("read %d [%s] offset %d\n", n, buf, (int)Boffset(b));
	b->seek(0, 0);
	line = b->rdstr('\n', 1);
	print("seek+rdstr [%s]\n", line);
	Bterm(b);

	/* Binit over an existing fd, method init */
	fd = 1;
	out.init(fd, OWRITE);
	out.print("to stdout via Biobuf %d\n", 42);
	out.flush();
	unlink(path);
}
