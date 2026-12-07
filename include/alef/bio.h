/*
 * <bio.h>: buffered I/O for Alef (Plan 9's libbio), over the runtime's C
 * implementation (libalef/rt/common/bio/). Both spellings work:
 *
 *	b = Bopen("f", OREAD);	c = Bgetc(b);	Bterm(b);	(C style)
 *	b = Bopen("f", OREAD);	c = b->getc();	b->term();	(Alef methods)
 *
 * The data layout must stay identical to include/compat/bio.h's
 * struct Biobuf (the runtime reads and writes it directly).
 */
#ifndef ALEF_BIO_H
#define ALEF_BIO_H

enum
{
	Bsize		= 8*1024,
	Bungetsize	= 4,		/* space for ungetc */
	Bmagic		= 0x314159,
	Beof		= -1,
	Bbad		= -2,
	Binactive	= 0,		/* states */
	Bractive,
	Bwactive,
	Bracteof,
	Bend,
};

adt Biobuf
{
	int	icount;		/* neg num of bytes at eob */
	int	ocount;		/* num of bytes at bob */
	int	rdlen;		/* num of bytes after rdline (C: rdline; renamed so it
				   doesn't hide the rdline method below) */
	int	runesize;	/* num of bytes of last getrune */
	int	state;		/* r/w/inactive */
	int	fid;		/* open file */
	int	flag;		/* magic if malloc'ed */
	lint	off;		/* offset of buffer in file */
	int	bsize;		/* size of buffer */
	byte*	bbuf;		/* pointer to beginning of buffer */
	byte*	ebuf;		/* pointer to end of buffer */
	byte*	gbuf;		/* pointer to good data in buf */
	byte	b[Bungetsize+Bsize];

	int	init(*Biobuf, int, int);
	int	term(*Biobuf);
	int	fildes(*Biobuf);
	int	flush(*Biobuf);
	int	buffered(*Biobuf);
	int	getc(*Biobuf);
	int	ungetc(*Biobuf);
	int	getrune(*Biobuf);
	int	ungetrune(*Biobuf);
	int	putc(*Biobuf, int);
	int	putrune(*Biobuf, int);
	void*	rdline(*Biobuf, int);
	byte*	rdstr(*Biobuf, int, int);
	int	linelen(*Biobuf);
	int	read(*Biobuf, void*, int);
	int	write(*Biobuf, void*, int);
	lint	seek(*Biobuf, lint, int);
	lint	offset(*Biobuf);
	int	print(*Biobuf, byte*, ...);
};

Biobuf*	Bopen(byte*, int);
Biobuf*	Bfdopen(int, int);
int	Binit(Biobuf*, int, int);
int	Bterm(Biobuf*);
int	Bfildes(Biobuf*);
int	Bflush(Biobuf*);
int	Bbuffered(Biobuf*);
int	Bgetc(Biobuf*);
int	Bungetc(Biobuf*);
int	Bgetrune(Biobuf*);
int	Bungetrune(Biobuf*);
int	Bputc(Biobuf*, int);
int	Bputrune(Biobuf*, int);
void*	Brdline(Biobuf*, int);
byte*	Brdstr(Biobuf*, int, int);
int	Blinelen(Biobuf*);
int	Bread(Biobuf*, void*, int);
int	Bwrite(Biobuf*, void*, int);
lint	Bseek(Biobuf*, lint, int);
lint	Boffset(Biobuf*);
int	Bprint(Biobuf*, byte*, ...);

#endif
