/*
 * <bio.h>'s Biobuf methods (b->getc() compiles to Biobuf_getc(b)): thin
 * forwards to the runtime's libbio functions (libalef/rt/common/bio/).
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include <stdarg.h>

int	Biobuf_init(Biobuf *b, int fd, int mode)	{ return Binit(b, fd, mode); }
int	Biobuf_term(Biobuf *b)			{ return Bterm(b); }
int	Biobuf_fildes(Biobuf *b)		{ return Bfildes(b); }
int	Biobuf_flush(Biobuf *b)			{ return Bflush(b); }
int	Biobuf_buffered(Biobuf *b)		{ return Bbuffered(b); }
int	Biobuf_getc(Biobuf *b)			{ return Bgetc(b); }
int	Biobuf_ungetc(Biobuf *b)		{ return Bungetc(b); }
int	Biobuf_getrune(Biobuf *b)		{ return Bgetrune(b); }
int	Biobuf_ungetrune(Biobuf *b)		{ return Bungetrune(b); }
int	Biobuf_putc(Biobuf *b, int c)		{ return Bputc(b, c); }
int	Biobuf_putrune(Biobuf *b, int r)	{ return Bputrune(b, r); }
void*	Biobuf_rdline(Biobuf *b, int delim)	{ return Brdline(b, delim); }
char*	Biobuf_rdstr(Biobuf *b, int delim, int nul)	{ return Brdstr(b, delim, nul); }
int	Biobuf_linelen(Biobuf *b)		{ return Blinelen(b); }
int	Biobuf_read(Biobuf *b, void *p, int n)	{ return Bread(b, p, n); }
int	Biobuf_write(Biobuf *b, void *p, int n)	{ return Bwrite(b, p, n); }
vlong	Biobuf_seek(Biobuf *b, vlong off, int w)	{ return Bseek(b, off, w); }
vlong	Biobuf_offset(Biobuf *b)		{ return Boffset(b); }

int
Biobuf_print(Biobuf *b, char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = Bvprint(b, fmt, ap);
	va_end(ap);
	return n;
}
