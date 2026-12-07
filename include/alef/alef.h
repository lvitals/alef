/*
 * <alef.h>: the Alef-language standard library, for .l sources.
 *
 * This is the portable part of Plan 9's own Alef <alef.h> (the original
 * lives in alef-orig/sys/include/alef/alef.h) mapped onto POSIX:
 *
 *  - implemented in C by the runtime (libalef/rt/, libalefrt.so):
 *    formatted print, errors/exits, runes/UTF-8, tokenize/getfields,
 *    readn, getuser, Inf/NaN, and the Lock/QLock adts;
 *  - implemented in Alef by the standard library (libalef/std/*.l,
 *    libalefstd*.a): Arg, fatal, strtoi/strtoui/pow10, random numbers,
 *    RWlock/Ref, regular expressions (<regexp.h>).
 *
 * What the C library already provides with the same meaning (strlen,
 * memcpy, malloc, sin, open, read, ...) is NOT redeclared here: include
 * <string.h>, <math.h>, <unistd.h>, ... next to <alef.h>, as in C.
 * Declarations are bare, never `extern` (see libalef/std/README.md).
 *
 * Buffered I/O: <bio.h>. Regular expressions: <regexp.h>.
 */
#ifndef ALEF_ALEF_H
#define ALEF_ALEF_H

#include <stdarg.h>

typedef uint Rune;

enum
{
	ERRLEN	=	64,
	ERRMAX	=	128,

	/* open */
	OREAD	=	0,
	OWRITE	=	1,
	ORDWR	=	2,
	OEXEC	=	3,
	OTRUNC	=	16,
	OCEXEC	=	32,
	ORCLOSE	=	64,
	OEXCL	=	0x1000,

	/* runes */
	UTFmax		= 4,		/* maximum bytes per rune */
	Runesync	= 0x80,		/* cannot represent part of a UTF sequence (<) */
	Runeself	= 0x80,		/* rune and UTF sequences are the same (<) */
	Runeerror	= 0xFFFD,	/* decoding error in UTF */
};

/*
 * print routines (the runtime's fmt: %d %s %c %x %f %r ...)
 */
int	print(byte*, ...);
int	fprint(int, byte*, ...);
int	sprint(byte*, byte*, ...);
int	snprint(byte*, int, byte*, ...);
byte*	seprint(byte*, byte*, byte*, ...);
byte*	smprint(byte*, ...);
int	vfprint(int, byte*, va_list);	/* va_list forms, for `...` wrappers */
int	vsnprint(byte*, int, byte*, va_list);
byte*	vseprint(byte*, byte*, byte*, va_list);
/* the original's name for vseprint: doprint(buf, e, fmt, ...) in a
 * function taking `...' hands it that function's own arguments */
byte*	doprint(byte*, byte*, byte*, va_list);
byte*	vsmprint(byte*, va_list);

/*
 * user-defined print verbs: fmtinstall('P', Pfmt) makes print("%P", p)
 * call Pfmt(f), which reads its argument with va_arg(f->args, T) and
 * writes with fmtprint/fmtstrcpy/fmtrune. Layout of the runtime's Fmt
 * (include/compat/fmt.h).
 */
aggr Fmt
{
	byte	runes;		/* output buffer is runes or chars? */
	void	*start;		/* of buffer */
	void	*to;		/* current place in the buffer */
	void	*stop;		/* end of the buffer; overwritten if flush fails */
	void	*flush;		/* int (*)(Fmt*): called when to == stop */
	void	*farg;		/* to make flush a closure */
	int	nfmt;		/* num chars formatted so far */
	va_list	args;		/* args passed to dofmt */
	Rune	r;		/* % format Rune */
	int	width;
	int	prec;
	ulint	flags;
	byte	*decimal;	/* decimal point; cannot be "" */
	byte	*thousands;	/* separator for thousands */
	byte	*grouping;	/* descriptor of separator placement */
};

enum
{
	FmtWidth	= 1,
	FmtLeft		= FmtWidth << 1,
	FmtPrec		= FmtLeft << 1,
	FmtSharp	= FmtPrec << 1,
	FmtSpace	= FmtSharp << 1,
	FmtSign		= FmtSpace << 1,
	FmtApost	= FmtSign << 1,
	FmtZero		= FmtApost << 1,
	FmtUnsigned	= FmtZero << 1,
	FmtShort	= FmtUnsigned << 1,
	FmtLong		= FmtShort << 1,
	FmtVLong	= FmtLong << 1,
	FmtComma	= FmtVLong << 1,
	FmtByte		= FmtComma << 1,
	FmtLDouble	= FmtByte << 1,
	FmtFlag		= FmtLDouble << 1,
};

int	fmtinstall(int, int (*)(Fmt*));
int	fmtprint(Fmt*, byte*, ...);
int	fmtvprint(Fmt*, byte*, va_list);
int	fmtstrcpy(Fmt*, byte*);
int	fmtrune(Fmt*, int);
int	fmtrunestrcpy(Fmt*, Rune*);

/*
 * process, errors
 */
void	exits(byte*);
void	_exits(byte*);
void	terminate(void*);
void	fatal(byte*, ...);		/* "argv0: msg" to fd 2, then exits */
void	sysfatal(byte*, ...);
int	errstr(byte*, uint);
void	rerrstr(byte*, uint);
void	werrstr(byte*, ...);
byte*	getuser(void);
int	readn(int, void*, int);

/*
 * command-line arguments
 */
aggr Arg
{
	byte	*arg0;
	int	ac;
	byte	**av;
	byte	*p;
};

Arg*	arginit(int, byte**);
Rune	argopt(Arg*);
byte*	argf(Arg*);

/*
 * strings
 */
int	tokenize(byte*, byte**, int);
int	getfields(byte*, byte**, int, int, byte*);
int	strtoi(byte*, byte**, int);
uint	strtoui(byte*, byte**, int);

/*
 * runes and UTF-8
 */
int	runetochar(byte*, Rune*);
int	chartorune(Rune*, byte*);
int	runelen(int);
int	runenlen(Rune*, int);
int	fullrune(byte*, int);
int	utflen(byte*);
int	utfnlen(byte*, int);
byte*	utfrune(byte*, int);
byte*	utfrrune(byte*, int);
byte*	utfutf(byte*, byte*);
byte*	utfecpy(byte*, byte*, byte*);
int	isalpharune(Rune);
int	islowerrune(Rune);
int	isupperrune(Rune);
int	isspacerune(Rune);
int	istitlerune(Rune);
Rune	tolowerrune(Rune);
Rune	toupperrune(Rune);
Rune	totitlerune(Rune);

/*
 * floating point
 */
float	Inf(int);
float	NaN(void);
int	isInf(float, int);
int	isNaN(float);
float	pow10(int);

/*
 * random numbers
 */
void	srand(uint);
int	lrand(void);
int	nrand(int);
float	frand(void);

/*
 * synchronisation: between procs and between the tasks of one proc
 */
adt Lock
{
	int	val;

	void	lock(*Lock);
	void	unlock(*Lock);
	int	canlock(*Lock);
};

adt QLock
{
	Lock	use;
	int	used;
	void	*queue;

	void	lock(*QLock);
	void	unlock(*QLock);
	int	canlock(*QLock);
};

adt RWlock
{
	Lock	l;
	QLock	x;
	QLock	k;
	int	readers;

	void	Rlock(*RWlock);
	void	Runlock(*RWlock);
	void	Wlock(*RWlock);
	void	Wunlock(*RWlock);
};

adt Ref
{
	Lock	l;
	int	cnt;

	int	inc(*Ref);
	int	dec(*Ref);
	int	ref(*Ref);
};

/*
 * Rendez: sleep until woken, under the QLock l the caller holds around
 * both calls (sleep releases it while asleep and takes it back).
 * wakeup wakes the first sleeper and returns 1, or returns 0 if none;
 * wakeupall wakes every sleeper and returns how many. Between procs
 * and between the tasks of one proc alike. Storage from alloc (or a
 * zeroed global) is an empty Rendez; set l before the first sleep.
 */
adt Rendez
{
extern	QLock	*l;
	void	*head;
	void	*tail;

	void	sleep(*Rendez);
	int	wakeup(*Rendez);
	int	wakeupall(*Rendez);
};

/* Yield the current task for at least usec microseconds. */
int	usleep(unsigned usec);

/*
 * processes (users_guide.md, "Miscellaneous Features"). ALEF_stack:
 * bytes of stack for each proc and task created after it is set, 0 for
 * the defaults. ALEF_rflags: what a proc shares with its parent, in
 * Plan 9 rfork terms; a proc is a thread here, so only the default,
 * RFPROC|RFMEM|RFNOWAIT, is possible - a proc statement with any other
 * value stops the program with a message.
 */
enum
{
	RFNAMEG		= (1<<0),
	RFENVG		= (1<<1),
	RFFDG		= (1<<2),
	RFNOTEG		= (1<<3),
	RFPROC		= (1<<4),
	RFMEM		= (1<<5),
	RFNOWAIT	= (1<<6),
};
extern	int	ALEF_stack;
extern	int	ALEF_rflags;

#endif
