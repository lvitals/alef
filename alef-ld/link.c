/*
 * This project's own file - no Plan9-Archive/alef equivalent (the
 * original never wrote its own final executable at all - see
 * elf64.h's own note). This is obj6.h's own "link.c": the last piece
 * the current implementation's "Falta fazer" #1 named ahead of time (`alef-ld`, the real
 * linker), built once real, unmodified Lua 5.4 source (lua/makefile's
 * own final link step, `lua.o` + `liblua.a` -> `lua`) actually needed
 * it, not before.
 *
 * Reads N relocatable object files (obj6.h - alefc -6 -o *.o's own
 * output) - given directly, or bundled inside any number of ar(1)
 * archives (liblua.a; the system `ar`/`ranlib` themselves stay fine to
 * use, same as everywhere else in this build - bundling already-
 * compiled .o files isn't code generation, only turning a .l/.c file
 * into machine code is what this project's own "Objetivo" forbids
 * leaning on gcc/clang/binutils for) - merges every file's code[]/
 * data[] into one flat image each, resolves every symbol by name
 * across all of them, patches every relocation, locates `main`, and
 * writes a real ELF64 executable via elf64write() - the EXACT same
 * writer a single-file `alefc -6` standalone build already uses,
 * unchanged.
 *
 * Archive members are pulled in lazily, same as a real `ld`: a `.a`
 * given on the command line only contributes the members that
 * actually resolve a symbol something else still needs (see
 * resolvearchives() below) - correct AND size-conscious for an
 * archive like runtime/bare/z80 → rtsoft-z80.a, where a plain 16-bit-int
 * z80 binary must not pay for the float64/int64 soft-runtime members it
 * never calls into. A `.o` file given directly (not inside an archive)
 * still always links in whole, exactly like a real `ld`.
 *
 * Standalone C, no dependency on this compiler's own front-end
 * (parl.h/globl.h) - same reasoning as elf64.c/asm6.c/obj6.c's own
 * headers: this tool only ever needs obj6.h's on-disk format and
 * elf64.h's own writer, nothing about Alef/C source or types at all.
 */
/*
 * _POSIX_C_SOURCE: needed under -std=c99 -pedantic (this project's own
 * CFLAGS) for mkstemp()/strdup() - both POSIX, neither ISO C99 - same
 * reasoning as every other file in this codebase that already needs a
 * real libc extension beyond strict C99 (e.g. libalef/rt/'s own
 * feature-test defines).
 */
#define _POSIX_C_SOURCE 200809L

#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <fnmatch.h>

#include "../objfmt/obj6.h"
#include <limits.h>
#ifdef ALEF_FEATURE_ELF
#include "../objfmt/elf64.h"
#include "../objfmt/elf32.h"
#ifdef ALEF_FEATURE_DWARF
#include "../objfmt/dwarf.h"
#endif
#endif
#include "../objfmt/riscv_reloc.h"
#include "../isa/isa_target.h"
#include "memscript.h"

static char *argv0;

/*
 * `-extralib <path>` - a real, confirmed gap self-hosting this
 * project's own compiler through itself found (Makefile.alef's own
 * final link step): `build/alefc2` genuinely calls real functions
 * from this project's OWN runtime (`print`/`fmtinstall`/Biobuf -
 * libalef/rt/, built as `build/libalefrt.a`), unlike an ordinary
 * `-6`-compiled program (which calls nothing from it at all - see
 * native.c's own `Inf()`-intrinsic note). ELF relocatable input is now
 * accepted alongside Obj6; -extralib still selects dynamic linkage.
 *
 * `-extralib` reuses that existing machinery instead of building a
 * new one: given the path to a real ELF64 `.so` (`build/libalefrt.so`
 * - a new sibling build of the same runtime sources, `-fPIC`), this
 * registers it as one more candidate `findlibraryfor()` searches
 * (readsoexports() already reads back ANY real ELF64 shared
 * library's own exported symbols generically, not just system ones),
 * and arranges for the final binary to actually find it again at
 * REAL RUNTIME too via a DT_RUNPATH of literal `$ORIGIN` (ld.so's own
 * "wherever the executable itself lives" token) - correct precisely
 * because Makefile.alef always keeps `alefc2` and `libalefrt.so`
 * sitting side by side in the same `build/` directory, not because
 * of anything about THIS specific path's own location. Multiple
 * `-extralib` flags are accepted (alefc's own runtime plus any
 * additional `.so` the driver forwards, e.g. a Lua C module given by
 * full path the same way a real `cc` link line does).
 */
/*
 * Multiple `-extralib path.so` flags are allowed: each registers one
 * more ELF64 shared library for `findlibraryfor()` to search before
 * ldconfig, and each contributes a DT_NEEDED. Self-host already uses
 * one (`libalefrt.so`); programs that also pull in a non-ldconfig
 * module (e.g. Lua's `lpeg.so` via a full path) need a second.
 */
enum { Maxextralibs = 16 };
#ifdef ALEF_FEATURE_ELF
static char *extralibpath[Maxextralibs];
static char *extralibsoname[Maxextralibs];
static int nextralibs;
static char *runpath;
static int shared;	/* -shared: see Dynexport */
#endif
static char *libcpath;
static char *versionscript;	/* -version-script: which exports stay (versionfilter()) */
static char *neededrunpath;	/* -needed-runpath: see builddynblob() */
static int exportdynamic;	/* -E: a dynamic executable exports its globals too
				 * (for the shared objects it loads - a Lua C module
				 * calling back into lua_*) */
static char *outsoname;	/* -soname: its DT_SONAME */

static void
fatal(char *fmt, ...)
{
	va_list arg;

	va_start(arg, fmt);
	fprintf(stderr, "%s: ", argv0);
	vfprintf(stderr, fmt, arg);
	fprintf(stderr, "\n");
	va_end(arg);
	exit(1);
}

/*
 * One input object file, whether given directly on the command line or
 * extracted from inside an ar(1) archive - obj6read()'s own out-params,
 * plus WHERE this file's own code[]/data[] landed once every input
 * file's buffers are concatenated into one merged image each (codebase/
 * database - computed once, right after every file is read, before any
 * relocation is patched: a Reloc's own `offset` is only meaningful
 * relative to ITS OWN file's code[]/data[] start, same as `Obj6Sym`'s
 * own `offset`).
 */
typedef struct Objfile Objfile;
struct Objfile
{
	long		align[8]; /* input section alignment, including ELF sh_addralign */
	int		elfinput;
	char		*name;	/* for diagnostics only - the member/file name, not a full path */
	unsigned char	*code;
	long		codelen;
	unsigned char	*data;
	long		datalen;
	long		bsslen;
	unsigned char	*rodata;
	long		rodatalen;
	unsigned char	*init;
	long		initlen;
	unsigned char	*fini;
	long		finilen;
	Obj6Sym		*syms;
	int		nsyms;
	Obj6Reloc	*relocs;
	int		nrelocs;
	long		codebase;
	long		database;
	long		bssbase;
	long		rodatabase;
	long		initbase;
	long		finibase;
	unsigned char	*tdata;		/* thread-local: obj6.h's obj6tdata */
	long		tdatalen;
	long		tbsslen;
	long		tdatabase;	/* each is a data[] offset: the TLS */
	long		tbssbase;	/* image's template (tbss past filesz) */
	char		*filename;
	Obj6Line	*lines;
	int		nlines;
	int		picmode;	/* obj6.h's obj6picmode: the code model it was compiled with */
	int		seg;	/* raw image: its SEGMENT of the memory script, or -1 */
	/* Name index over syms[], built on first lookup - see
	 * objsymindex(). Owned by whichever Objfile slot currently holds
	 * this struct: a member moves between pendingfiles[] and
	 * objfiles[] by struct assignment, and these travel with it. */
	int		*symbuckets;
	int		*symnext;
	int		nsymbuckets;
};

enum { Maxobjfiles = 4096 };
static Objfile objfiles[Maxobjfiles];
static int nobjfiles;

/*
 * Archive members read but not yet known to be needed - see
 * resolvearchives(). Same Objfile shape and same Maxobjfiles cap as
 * `objfiles[]` itself (a member moves from here into `objfiles[]`
 * outright, by struct assignment, the moment it's pulled in).
 */
static Objfile pendingfiles[Maxobjfiles];
static int npendingfiles;

/*
 * Every GLOBAL symbol (real C `extern`/non-`static` linkage - obj6.h's
 * own Obj6Sym.global note) any input file DEFINES, keyed by name across
 * ALL of them - the cross-file half of symbol resolution (resolvesym()
 * below tries a Reloc's OWN file first, for a same-file static self-
 * reference - see queuefuncreloc()'s own note in native.c on why THAT
 * case can target a non-global symbol even across this same merge
 * step - before ever falling back to this table). `addr`: the real,
 * final, absolute address once this whole file's own code/data is
 * placed in the merged image (elf64base/seg_data_base + this file's
 * own codebase/database + the symbol's own local offset) - computed
 * once, right after every file's codebase/database is known, same as
 * Objfile's own note.
 */
typedef struct Globalsym Globalsym;
struct Globalsym
{
	char	name[Obj6NameMax];
	int	section;
	long	addr;
	int	weak;
	char	*fromfile;
};

enum { Maxglobalsyms = 65536 };
static Globalsym globalsyms[Maxglobalsyms];
static int nglobalsyms;

/*
 * Name index over globalsyms[], and over one Objfile's own syms[]
 * (objsymindex() below). Every lookup here used to be a linear scan
 * with a strcmp per entry, which is unnoticeable for the handful of
 * symbols a hand-written .o or an archive member has and quadratic for
 * a real single-file amalgamation: sqlite3.c defines tens of thousands
 * of names AND relocates against tens of thousands, and
 * resolvearchives() asks symdefinedlocal() once per relocation, so
 * linking one such object spent ~17 seconds in strcmp alone.
 *
 * A bucket holds a 1-based syms[]/globalsyms[] index (0 meaning empty),
 * so a zero-initialized static array is already a valid empty table and
 * nothing has to be filled with -1 first. Collisions chain through a
 * parallel `next` array rather than a field inside the entry, which
 * keeps Globalsym and Obj6Sym (a real on-disk object format struct)
 * exactly as they are.
 */
enum { Globalsymbuckets = 2 * Maxglobalsyms };	/* power of two: index is a mask */
static int globalsymbuckets[Globalsymbuckets];
static int globalsymnext[Maxglobalsyms];

static unsigned long
namehash(const char *s)
{
	unsigned long h;

	h = 5381;
	for(; *s != 0; s++)
		h = h*33 + (unsigned char)*s;
	return h;
}

/*
 * globalsyms[] stores names truncated to Obj6NameMax-1, so a name
 * longer than that never compared equal to a stored one and never will;
 * hashing only the part that survives truncation keeps an over-long
 * lookup landing in the same bucket as the entry it is being compared
 * against instead of a random one.
 */
static unsigned long
globalsymhash(const char *s)
{
	unsigned long h;
	int n;

	h = 5381;
	for(n = 0; n < Obj6NameMax-1 && s[n] != 0; n++)
		h = h*33 + (unsigned char)s[n];
	return h;
}

/* raw image: each object's data starts on this boundary (8 on 64-bit
 * machines, whose words need it; 1 on the Z80, where every byte counts) */
static long binalign = 1;

#ifdef ALEF_FEATURE_ELF
/* Final .rodata / .data load addresses (may rise above the preferred
 * elf64rodatabase / elf64database when .text is large enough to collide). */
static uint64_t seg_rodata_base;	/* set from elf64rodatabase in main() */
static uint64_t seg_data_base;	/* set from elf64database in main() */
/* the TLS image (main()): data[] offset, .tbss start within it, size */
enum { Tlsalign = 64, Tlsfilealign = 64 };	/* an object's own TLS needs at most 64 */
static long tlsimage, tlsbssoff, tlsmemsz;

static void
setseglayout(long hdrsz, long codelen, long rodatalen, int hasrw)
{
	elf64seglayout((uint64_t)hdrsz + (uint64_t)codelen, rodatalen, hasrw,
		&seg_rodata_base, &seg_data_base);
}

static void
adjustglobalsymbases(uint64_t old_ro, uint64_t old_da)
{
	int i;
	int64_t dro, dda;

	if(old_ro == seg_rodata_base && old_da == seg_data_base)
		return;
	dro = (int64_t)seg_rodata_base - (int64_t)old_ro;
	dda = (int64_t)seg_data_base - (int64_t)old_da;
	for(i = 0; i < nglobalsyms; i++){
		if(globalsyms[i].section == Obj6Code)
			continue;
		if(globalsyms[i].section == Obj6Rodata)
			globalsyms[i].addr += dro;
		else
			globalsyms[i].addr += dda;
	}
}
#endif

static void *
xmalloc(long n)
{
	void *p;

	if(n == 0)
		return NULL;
	p = malloc(n);
	if(p == NULL)
		fatal("out of memory (%ld bytes)", n);
	return p;
}

/*
 * ar(1) archives (GNU format, the system `ar`'s own default - confirmed
 * against liblua.a directly, byte for byte): an 8-byte magic
 * ("!<arch>\n"), then one 60-byte header per member (name[16] mtime[12]
 * uid[6] gid[6] mode[8] size[10] end[2]=="`\n"), immediately followed
 * by that many bytes of real member data, padded to an even offset (one
 * extra '\n' byte when size is odd) before the next header. GNU ar
 * always suffixes a member's own name with '/' inside the fixed 16-byte
 * field (even a short one, unlike BSD ar) and uses two special members
 * for names too long to fit that field: "/" (a symbol table this linker
 * still has no use for - resolvearchives() finds a defining member by
 * reading every member's own real Obj6Sym table instead, needing no
 * separate index) and "//" (a long-
 * name table, indexed by later members via "/<decimal offset>" in their
 * OWN name field instead of a real name). Neither ever comes up in
 * practice here (every real Lua 5.4 source file's own object-file name,
 * e.g. "lapi.o", is far under the 15 real characters GNU ar's own fixed
 * field allows before it would need one) - skipped defensively rather
 * than assumed away, so a real member is never misread as one.
 */
enum { Armagiclen = 8, Arhdrlen = 60 };
static char armagic[] = "!<arch>\n";

static int
isarchive(unsigned char *buf, long n)
{
	return n >= Armagiclen && memcmp(buf, armagic, Armagiclen) == 0;
}

#include "elfobj.h"

static void
readobjfrombuf(Objfile *arr, int *narr, char *membername, unsigned char *buf, long n)
{
	char tmppath[] = "/tmp/alef6l-XXXXXX";
	int fd;
	Objfile *f;

	if(*narr >= Maxobjfiles)
		fatal("more than %d object files (alef-ld's own internal limit)", Maxobjfiles);

	f = &arr[(*narr)++];
	/* A pendingfiles[] slot can already hold a stale copy of a member
	 * that resolvearchives() moved out of it, symbuckets pointer and
	 * all; the readers below rely on every field they do not set being
	 * zero, which for a fresh slot only static initialization gave. */
	memset(f, 0, sizeof *f);
	f->name = strdup(membername);
#ifdef ALEF_FEATURE_ELF
	if(n >= 4 && memcmp(buf, "\177ELF", 4) == 0){
		readelfobj(f, buf, n);
		return;
	}
#endif

	/*
	 * obj6read() only knows how to read a real file by path (obj6.h)
	 * - simplest, smallest change to reuse it unmodified for an
	 * archive member that only ever exists as an in-memory byte
	 * range: spill it to a real (private, 0600, unlinked right
	 * after) temp file and read that back, rather than teaching
	 * obj6.c a second, buffer-based entry point only this one caller
	 * would ever use.
	 */
	fd = mkstemp(tmppath);
	if(fd < 0)
		fatal("mkstemp: %s", strerror(errno));
	if(write(fd, buf, n) != n)
		fatal("failed writing a temp file for archive member '%s'", membername);
	close(fd);

	if(obj6read(tmppath, &f->code, &f->codelen, &f->data, &f->datalen, &f->bsslen,
	    &f->rodata, &f->rodatalen,
	    &f->init, &f->initlen, &f->fini, &f->finilen,
	    &f->syms, &f->nsyms, &f->relocs, &f->nrelocs,
	    &f->filename, &f->lines, &f->nlines) != 0){
		unlink(tmppath);
		fatal("'%s': not a valid object file of this project's own format (obj6.h)", membername);
	}
	f->tdata = obj6tdata;
	f->tdatalen = obj6tdatalen;
	f->tbsslen = obj6tbsslen;
	f->picmode = obj6picmode;
	f->align[Obj6Bss] = obj6bssalign;
	unlink(tmppath);
}

static void
readarchive(char *path, unsigned char *buf, long n)
{
	long off;
	char name[17], sizebuf[11];
	char *longnames = NULL;
	long longnameslen = 0;
	char resolved[256];
	long size;
	char *p;

	off = Armagiclen;
	while(off + Arhdrlen <= n){
		memcpy(name, buf+off, 16);
		name[16] = 0;
		memcpy(sizebuf, buf+off+48, 10);
		sizebuf[10] = 0;
		size = atol(sizebuf);

		p = name + strlen(name);
		while(p > name && p[-1] == ' ')
			*--p = 0;
		if(p > name && p[-1] == '/')
			*--p = 0;

		off += Arhdrlen;
		if(off + size > n)
			fatal("'%s': truncated .a archive (member '%s' declares %ld bytes, "
				"only %ld remain)", path, name, size, n-off);
		/*
		 * GNU ar: "/" is the symbol table, "//" the long-name table
		 * (kept for resolving "/<offset>" references, below), and
		 * "/<decimal offset>" a REAL member whose name (longer than 15
		 * characters) lives in that table - every long-named member,
		 * e.g. musl's rem_pio2_large.o, is one of these.
		 */
		if(strcmp(name, "//") == 0){
			longnames = (char*)buf+off;
			longnameslen = size;
		}else if(name[0] == '/' && name[1] >= '0' && name[1] <= '9'){
			long lo = atol(name+1), k = 0;

			if(longnames != NULL && lo < longnameslen){
				while(lo+k < longnameslen && longnames[lo+k] != '/' && longnames[lo+k] != '\n' && k < 255){
					resolved[k] = longnames[lo+k];
					k++;
				}
				resolved[k] = 0;
			}else
				strcpy(resolved, name);
			readobjfrombuf(pendingfiles, &npendingfiles, resolved, buf+off, size);
		}else if(name[0] != 0 && name[0] != '/')
			readobjfrombuf(pendingfiles, &npendingfiles, name, buf+off, size);
		off += size;
		if(size & 1)
			off++;
	}
}

static unsigned char *
readfile(char *path, long *np)
{
	int fd;
	unsigned char *buf;
	long n, cap, r;

	fd = open(path, O_RDONLY);
	if(fd < 0)
		fatal("'%s': %s", path, strerror(errno));

	cap = 1<<20;
	buf = xmalloc(cap);
	n = 0;
	for(;;){
		if(n == cap){
			cap *= 2;
			buf = realloc(buf, cap);
			if(buf == NULL)
				fatal("out of memory reading '%s'", path);
		}
		r = read(fd, buf+n, cap-n);
		if(r < 0)
			fatal("reading '%s': %s", path, strerror(errno));
		if(r == 0)
			break;
		n += r;
	}
	close(fd);
	*np = n;
	return buf;
}

static void
addinput(char *path)
{
	unsigned char *buf;
	long n;
	char *base;

	buf = readfile(path, &n);
	base = strrchr(path, '/');
	base = base ? base+1 : path;

	if(isarchive(buf, n)){
		readarchive(path, buf, n);
		free(buf);
		return;
	}

	readobjfrombuf(objfiles, &nobjfiles, base, buf, n);
	free(buf);
}

/* --defsym name=value: an absolute symbol, as GNU ld's (raw images) */
enum { Maxdefsyms = 256 };
static char *defsyms[Maxdefsyms];
static int ndefsyms;

/* One GLOBAL symbol's own final, absolute address - fatal on a name
 * defined GLOBAL by more than one input file (real C's own "multiple
 * definition" link error), same as any real linker. */
static void
addglobalsym(char *name, int section, long addr, int weak, char *fromfile)
{
	int i, b;

	b = (int)(globalsymhash(name) & (Globalsymbuckets - 1));
	for(i = globalsymbuckets[b]; i != 0; i = globalsymnext[i-1])
		if(strcmp(globalsyms[i-1].name, name) == 0) {
			/* ELF's own weak rules: a strong definition beats a
			 * weak one wherever it appears; two weak ones keep
			 * the first; only two strong ones conflict. */
			if(weak)
				return;
			if(globalsyms[i-1].weak) {
				globalsyms[i-1].section = section;
				globalsyms[i-1].addr = addr;
				globalsyms[i-1].weak = 0;
				globalsyms[i-1].fromfile = fromfile;
				return;
			}
			fatal("symbol '%s' defined more than once (in '%s' and in '%s')",
				name, globalsyms[i-1].fromfile, fromfile);
		}
	if(nglobalsyms >= Maxglobalsyms)
		fatal("more than %d global symbols (alef-ld's own internal limit)", Maxglobalsyms);
	strncpy(globalsyms[nglobalsyms].name, name, Obj6NameMax-1);
	globalsyms[nglobalsyms].name[Obj6NameMax-1] = 0;
	globalsyms[nglobalsyms].section = section;
	globalsyms[nglobalsyms].addr = addr;
	globalsyms[nglobalsyms].weak = weak;
	globalsyms[nglobalsyms].fromfile = fromfile;
	globalsymnext[nglobalsyms] = globalsymbuckets[b];
	globalsymbuckets[b] = nglobalsyms + 1;
	nglobalsyms++;
}

static Globalsym *
findglobalsym(char *name)
{
	int i, b;

	b = (int)(globalsymhash(name) & (Globalsymbuckets - 1));
	for(i = globalsymbuckets[b]; i != 0; i = globalsymnext[i-1])
		if(strcmp(globalsyms[i-1].name, name) == 0)
			return &globalsyms[i-1];
	return NULL;
}

static long
objdatabase(Objfile *f, int section)
{
	switch(section){
	case Obj6Data: return f->database;
	case Obj6Bss: return f->bssbase;
	case Obj6Rodata: return f->rodatabase;
	case Obj6Init: return f->initbase;
	case Obj6Fini: return f->finibase;
	case Obj6Tdata: return f->tdatabase;
	case Obj6Tbss: return f->tbssbase;
	default: fatal("invalid data section %d in '%s'", section, f->name);
	}
	return 0;
}

/*
 * Build `f`'s own name -> syms[] index if it has none yet. Sized to
 * twice nsyms rounded up to a power of two, so a bucket index is a mask
 * and chains stay short. Filled back to front, so each chain runs in
 * ascending syms[] order and a lookup finds the same entry the linear
 * scan this replaced would have found first - which matters for
 * resolvesym(), whose answer depends on WHICH entry of a repeated name
 * it sees, not merely that one exists.
 */
static void
objsymindex(Objfile *f)
{
	int i, b, nb;

	if(f->symbuckets != NULL || f->nsyms <= 0)
		return;
	for(nb = 64; nb < 2 * f->nsyms; nb *= 2)
		;
	f->symbuckets = xmalloc((long)nb * sizeof *f->symbuckets);
	f->symnext = xmalloc((long)f->nsyms * sizeof *f->symnext);
	f->nsymbuckets = nb;
	memset(f->symbuckets, 0, (long)nb * sizeof *f->symbuckets);
	for(i = f->nsyms - 1; i >= 0; i--){
		b = (int)(namehash(f->syms[i].name) & (nb - 1));
		f->symnext[i] = f->symbuckets[b];
		f->symbuckets[b] = i + 1;
	}
}

/* The first symbol table entry in `f` named `name`, global or not - the
 * same same-file match resolvesym() itself falls back to for a static
 * self-reference (see this file's own header on why that's legal). */
static Obj6Sym *
findsymlocal(Objfile *f, char *name)
{
	int i;

	objsymindex(f);
	if(f->symbuckets == NULL)
		return NULL;
	i = f->symbuckets[namehash(name) & (unsigned long)(f->nsymbuckets - 1)];
	for(; i != 0; i = f->symnext[i-1])
		if(strcmp(f->syms[i-1].name, name) == 0)
			return &f->syms[i-1];
	return NULL;
}

static int
symdefinedlocal(Objfile *f, char *name)
{
	return findsymlocal(f, name) != NULL;
}

/* A GLOBAL (real C extern) definition of `name` in `f` - the only
 * kind visible across files, and so the only kind that can make an
 * archive member worth pulling in. */
static int
symdefinedglobalin(Objfile *f, char *name)
{
	int i;

	objsymindex(f);
	if(f->symbuckets == NULL)
		return 0;
	i = f->symbuckets[namehash(name) & (unsigned long)(f->nsymbuckets - 1)];
	for(; i != 0; i = f->symnext[i-1])
		if(f->syms[i-1].global && strcmp(f->syms[i-1].name, name) == 0)
			return 1;
	return 0;
}

static int
objfilesdefineglobal(char *name)
{
	int i;

	for(i = 0; i < nobjfiles; i++)
		if(symdefinedglobalin(&objfiles[i], name))
			return 1;
	return 0;
}

/*
 * Real lazy archive-member selection, run once right after every
 * command-line input is read (both direct .o files, already in
 * objfiles[], and .a members, held back in pendingfiles[] by
 * readarchive() until wanted). A fixpoint over every currently
 * activated file's own relocations: whenever one names a symbol
 * that's neither satisfied locally nor by another already-activated
 * file, and some pending archive member DOES define it globally, that
 * member is pulled into objfiles[] outright (struct copy - `arr[n++]
 * = pendingfiles[k]` - same ownership-transfer reasoning as any other
 * Objfile) and removed from the pending pool. Pulling a member in can
 * itself create new unresolved names (its own relocations), so this
 * repeats until a full pass over objfiles[] activates nothing new -
 * exactly the chained-dependency case runtime/bare/z80 (rtsoft-z80.a) needs
 * (e.g. a long-division member calling into the same archive's
 * shared byte-primitive member).
 *
 * A name nothing here ever defines is deliberately left alone: it
 * stays unresolved, and whatever downstream step scans relocations
 * next (resolvesym()'s fatal(), or main()'s own `-d` dynamic-import
 * discovery) reports it exactly as it always has - this function only
 * ever ADDS files to objfiles[], never decides an unresolved name is
 * an error.
 */
static void
resolvearchives(void)
{
	int i, j, k, changed;

	do {
		changed = 0;
		for(i = 0; i < nobjfiles; i++){
			Objfile *f = &objfiles[i];

			for(j = 0; j < f->nrelocs; j++){
				char *name = f->relocs[j].name;

				if(symdefinedlocal(f, name) || objfilesdefineglobal(name))
					continue;
				for(k = 0; k < npendingfiles; k++){
					if(!symdefinedglobalin(&pendingfiles[k], name))
						continue;
					if(nobjfiles >= Maxobjfiles)
						fatal("more than %d active object files after archive selection",
							Maxobjfiles);
					objfiles[nobjfiles++] = pendingfiles[k];
					pendingfiles[k] = pendingfiles[--npendingfiles];
					changed = 1;
					break;
				}
			}
		}
	} while(changed);
}


static void
put32(unsigned char *p, uint32_t v)
{
	p[0] = v; p[1] = v>>8; p[2] = v>>16; p[3] = v>>24;
}

static void
put64(unsigned char *p, uint64_t v)
{
	put32(p, (uint32_t)v);
	put32(p+4, (uint32_t)(v>>32));
}

/*
 * How a diagnostic names an input object: its source file when the
 * object recorded one (a compiler driver's temporary .o says nothing to
 * the user), else the object's own name.
 */
static char *
objdesc(Objfile *f)
{
	return f->filename != NULL && f->filename[0] != 0 ? f->filename : f->name;
}

/*
 * RelPCRel32/RelGotPCRel32/RelPlt32 (reloc.h): S + A - P, `target`
 * already holding S + A and `p` the field's own address. The image
 * here has a fixed address, so a GOT entry is only needed for a symbol
 * that already has one (`gotslot`: an imported data object, whose
 * resolved address IS its GOT slot); any other GOTPCREL load is
 * relaxed in place, `mov sym@GOTPCREL(%rip), %r` (8b) becoming
 * `lea sym(%rip), %r` (8d), the same bytes otherwise.
 */
static void
patchpcrel(unsigned char *slot, int type, long target, long p, int gotslot,
	Objfile *f, char *name)
{
	long v;

	if(type == RelGotPCRel32 && !gotslot){
		if(slot[-2] == 0xff && (slot[-1] == 0x15 || slot[-1] == 0x25)){
			/* GCC -fno-plt: keep the six-byte footprint and the same
			 * displacement position: call/jmp *GOT -> nop; call/jmp. */
			slot[-2] = 0x90;
			slot[-1] = slot[-1] == 0x15 ? 0xe8 : 0xe9;
		}else if(slot[-2] == 0x8b)
			slot[-2] = 0x8d;
		else
			fatal("'%s': GOTPCREL reference to '%s' is not a mov load; "
				"it needs a GOT entry, which this link does not build",
				objdesc(f), name);
	}
	v = target - p;
	if(v != (long)(int32_t)v)
		fatal("'%s': PC-relative reference to '%s' out of 32-bit range",
			objdesc(f), name);
	put32(slot, (uint32_t)v);
}

/* v, the value of a RISC-V relocation, fits the instruction's field: a
 * branch reaches 4 KiB, a jal 1 MiB, lui/auipc and the instruction after
 * it a signed 32-bit value (less the 0x800 the low half's sign takes) */
static void
checkriscv(Objfile *f, Obj6Reloc *r, long v)
{
	long lo, hi;

	switch(r->type){
	case RelRiscvBranch:
		lo = -4096;
		hi = 4094;
		break;
	case RelRiscvJal:
		lo = -1048576;
		hi = 1048574;
		break;
	default:
		lo = -2147483648L - 0x800;
		hi = 2147483647L - 0x800;
		break;
	}
	if(v < lo || v > hi)
		fatal("'%s': reference to '%s' out of reach (%ld)", objdesc(f), r->name, v);
	if((r->type == RelRiscvBranch || r->type == RelRiscvJal) && (v & 1))
		fatal("'%s': jump to '%s' at an odd distance (%ld)", objdesc(f), r->name, v);
}

static void
usage(void)
{
	fprintf(stderr, "usage: %s [-d] [-s] [-extralib path.so] [-runpath dir] [-m mapfile] "
		"[-march=arch] [--format=bin [--org=addr|--script=file] [--limit=addr] [--debug=file]] -o output file.o|file.a ...\n", argv0);
	exit(2);
}

#ifdef ALEF_FEATURE_ELF
/*
 * Whether Reloc `name` (from file `f`) resolves against something this
 * linker already has (its own file, or the cross-file global table) -
 * `resolvesym()`'s own two lookups, just without the fatal() on a miss,
 * for the dynamic-import discovery pass (below) to use as a plain
 * yes/no test before deciding whether a miss is a real error or a
 * legitimate system-libc import.
 */
static int
symfound(Objfile *f, char *name)
{
	if(findsymlocal(f, name) != NULL)
		return 1;
	return findglobalsym(name) != NULL;
}

/*
 * Real system libc linking (the current implementation's "Falta fazer" #1 - the
 * dynamic-vs-static decision it left open, resolved here in favor of
 * dynamic: the real system dynamic linker, findinterp()'s own note
 * below, does every bit of real symbol resolution against the real
 * libc.so.6 at runtime
 * - this file never has to parse or understand libc's own object code
 * at all, unlike the static alternative). Enabled only by `-d` (never
 * on by default - every EXISTING .l program under tests/link/ keeps
 * resolving purely against its own .o/.a inputs, fatal()ing on a
 * genuine miss exactly as before; `-d` is lua/makefile's own explicit
 * "yes, my remaining undefined symbols are real libc, go find them at
 * load time" opt-in, the same spirit as a real `-lc`).
 *
 * Two real, separate import SHAPES, matching the two ways this
 * project's own generated code can reference something it doesn't
 * itself define:
 *
 *   - A CALL (`RelPC32` - `funclabel()`'s own note, native.c) becomes
 *     a small PLT-style stub placed in the CODE segment itself
 *     (`JMP [rip+disp32]` through this import's own GOT slot - a
 *     REAL indirect jump, resolved by `ld.so` BEFORE this program's
 *     own `_start` ever runs, since `DF_1_NOW` forces every import
 *     eagerly resolved - no lazy-binding trampoline/resolver stub
 *     needed at all, unlike a real toolchain's default): the ORIGINAL
 *     rel32 CALL this project's own code already emits (unchanged,
 *     same encoding a call to another of this project's OWN object
 *     files already uses) is simply redirected to jump to the STUB's
 *     own address instead of a real function's - the stub then jumps
 *     again, through its GOT slot, straight into the REAL libc
 *     function. This is the general case: ANY unresolved function
 *     call becomes an import this way, no per-name whitelist needed
 *     (safe: a CALL's own target is never ambiguous about what
 *     "resolved" means - jump there).
 *   - A plain DATA READ (`RelAbs32`/`Dconst`-with-sym - native.c's own
 *     new special case for exactly `stdin`/`stdout`/`stderr`, real
 *     glibc GLOBAL VARIABLES, not functions) becomes a GOT slot only
 *     (`GLOB_DAT`-relocated, `ld.so` fills in the REAL address of the
 *     real `stdin` before `_start` runs) - native.c's own matching
 *     code ALREADY emits the extra dereference a plain data import
 *     needs (unlike a call, a raw address load has no instruction to
 *     hide a second indirection behind - see its own note). Narrow ON
 *     PURPOSE: unlike calls, a genuinely unresolved DATA reference
 *     that ISN'T one of these three exact, native.c-special-cased
 *     names is still a hard, fatal error here - this linker has no
 *     way to tell, from the Reloc alone, whether the code that
 *     produced it expects a real address (one indirection - wrong to
 *     treat as a dynamic import: it would read a POINTER's bit
 *     pattern as if it were the real value) or a GOT-style pointer-to-
 *     the-real-thing (two indirections - what a dynamic import
 *     actually provides) - only for these three names does native.c's
 *     own code generation KNOWINGLY produce the second shape.
 */
enum {
	R_X86_64_GLOB_DAT = 6,
	R_X86_64_JUMP_SLOT = 7,
	R_X86_64_TPOFF64 = 18,
};

static uint16_t
get16(unsigned char *p)
{
	return (uint16_t)p[0] | (uint16_t)p[1]<<8;
}

static uint64_t
get64(unsigned char *p)
{
	uint64_t lo, hi;
	int i;

	lo = 0; hi = 0;
	for(i = 0; i < 4; i++)
		lo |= (uint64_t)p[i] << (8*i);
	for(i = 0; i < 4; i++)
		hi |= (uint64_t)p[4+i] << (8*i);
	return lo | (hi << 32);
}

static uint32_t
get32(unsigned char *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

/*
 * Two real, platform-varying facts this linker needs but must never
 * guess at, either one - the real dynamic linker's own PATH (differs
 * by distribution: /lib64/ld-linux-x86-64.so.2 on some, /lib/ on
 * others, a whole different name entirely on a non-glibc system) and
 * the real C library's own SONAME (glibc calls it "libc.so.6" - a
 * different libc, e.g. musl, names it something else entirely) - both
 * asked of the system itself instead: this project's own binaries
 * (alef-ld's own currently-running executable included - /proc/self/exe,
 * always present for a running process on Linux) were linked by the
 * REAL system toolchain against the REAL dynamic linker AND the REAL
 * C library for THIS machine, so alef-ld's own ELF - its PT_INTERP segment,
 * and its own DT_NEEDED entry (alef-ld itself, plain C99, links against
 * nothing but the one C library any build needs) - already names both
 * exactly right. Reading them back out is a genuinely dynamic,
 * platform-agnostic answer, not a hardcoded guess at either a specific
 * distribution's file layout or a specific libc's own SONAME.
 * ALEF6LINTERP (an env override, same "whoever invokes this says
 * where to look" convention main.c's own ALEFINC/ALEFCSHIM already
 * use) still takes priority for the interpreter path, when set, for a
 * system where this process's own binary isn't a reliable source
 * (e.g. it was itself built statically).
 *
 * Both cached after the first real lookup: main() calls findinterp()
 * twice (once for elf64hdrsizedyn(), once for elf64writedyn() itself)
 * and both calls MUST see the exact same string - hdrsz (and so every
 * address computed from it) depends on this string's own length, so a
 * different answer the second time would silently corrupt every
 * offset in the file.
 */
enum { PT_LOAD = 1, PT_DYNAMIC = 2, PT_INTERP = 3 };
enum { DT_NEEDED = 1, DT_STRTAB = 5 };
enum { Maxselfloads = 32 };

static char selfinterp[4096];
static char selflibcname[256];
static int haveselfelf;

static uint64_t
vaddr2off(uint64_t vaddr, uint64_t *loadvaddr, uint64_t *loadoff, uint64_t *loadfilesz, int nloads)
{
	int i;

	for(i = 0; i < nloads; i++)
		if(vaddr >= loadvaddr[i] && vaddr < loadvaddr[i]+loadfilesz[i])
			return loadoff[i] + (vaddr - loadvaddr[i]);
	fatal("/proc/self/exe: virtual address 0x%llx outside every known PT_LOAD",
		(unsigned long long)vaddr);
	return 0;
}

static void
readselfelf(void)
{
	unsigned char ehdr[64], phdr[56], dyn[16];
	uint64_t loadvaddr[Maxselfloads], loadoff[Maxselfloads], loadfilesz[Maxselfloads];
	int nloads;
	uint64_t phoff, interpoff, interpsz, dynoff, dynsz, strtaboff, neededval;
	int haveinterp, havedyn, haveneeded;
	int fd, i, phnum, ndyn;

	fd = open("/proc/self/exe", O_RDONLY);
	if(fd < 0)
		fatal("/proc/self/exe: %s", strerror(errno));
	if(read(fd, ehdr, sizeof ehdr) != sizeof ehdr || memcmp(ehdr, "\x7f""ELF", 4) != 0)
		fatal("/proc/self/exe: not a valid ELF64 executable");
	phoff = get64(ehdr+32);
	phnum = get16(ehdr+56);

	nloads = 0;
	haveinterp = 0; interpoff = 0; interpsz = 0;
	havedyn = 0; dynoff = 0; dynsz = 0;
	for(i = 0; i < phnum; i++){
		uint32_t type;

		if(lseek(fd, (long)(phoff + (uint64_t)i*sizeof phdr), SEEK_SET) < 0 ||
		   read(fd, phdr, sizeof phdr) != sizeof phdr)
			fatal("/proc/self/exe: failed reading the program headers: %s", strerror(errno));
		type = get32(phdr);
		if(type == PT_INTERP){
			haveinterp = 1;
			interpoff = get64(phdr+8);
			interpsz = get64(phdr+32);
		}else if(type == PT_DYNAMIC){
			havedyn = 1;
			dynoff = get64(phdr+8);
			dynsz = get64(phdr+32);
		}else if(type == PT_LOAD && nloads < Maxselfloads){
			loadoff[nloads] = get64(phdr+8);
			loadvaddr[nloads] = get64(phdr+16);
			loadfilesz[nloads] = get64(phdr+32);
			nloads++;
		}
	}

	if(!haveinterp)
		fatal("/proc/self/exe has no PT_INTERP segment (statically linked?) - "
			"set ALEF6LINTERP to this system's real dynamic linker path");
	if(interpsz == 0 || interpsz >= sizeof selfinterp)
		fatal("/proc/self/exe: PT_INTERP has an invalid size (%llu)",
			(unsigned long long)interpsz);
	if(lseek(fd, (long)interpoff, SEEK_SET) < 0 ||
	   read(fd, selfinterp, (long)interpsz) != (long)interpsz)
		fatal("/proc/self/exe: failed reading the interpreter path: %s", strerror(errno));
	selfinterp[interpsz] = 0;

	if(!havedyn)
		fatal("/proc/self/exe has no PT_DYNAMIC segment (statically linked?) - "
			"set ALEF6LINTERP to this system's real dynamic linker path and "
			"see this file's own note on the C library SONAME instead");

	ndyn = (int)(dynsz/16);
	strtaboff = 0;
	haveneeded = 0; neededval = 0;
	/* Two passes over the same small array: DT_STRTAB can appear
	 * after DT_NEEDED in the file, and the NEEDED value only makes
	 * sense once STRTAB's own real file offset is known. */
	for(i = 0; i < ndyn; i++){
		int64_t tag;

		if(lseek(fd, (long)(dynoff + (uint64_t)i*16), SEEK_SET) < 0 ||
		   read(fd, dyn, sizeof dyn) != sizeof dyn)
			fatal("/proc/self/exe: failed reading the dynamic section: %s", strerror(errno));
		tag = (int64_t)get64(dyn);
		if(tag == DT_STRTAB)
			strtaboff = vaddr2off(get64(dyn+8), loadvaddr, loadoff, loadfilesz, nloads);
	}
	for(i = 0; i < ndyn && !haveneeded; i++){
		int64_t tag;

		if(lseek(fd, (long)(dynoff + (uint64_t)i*16), SEEK_SET) < 0 ||
		   read(fd, dyn, sizeof dyn) != sizeof dyn)
			fatal("/proc/self/exe: failed reading the dynamic section: %s", strerror(errno));
		tag = (int64_t)get64(dyn);
		if(tag == DT_NEEDED){
			neededval = get64(dyn+8);
			haveneeded = 1;
		}
	}
	if(!haveneeded)
		fatal("/proc/self/exe has no DT_NEEDED entry - it should depend on "
			"the real C library itself; set ALEF6LINTERP and see this "
			"file's own note on the C library SONAME");

	if(lseek(fd, (long)(strtaboff + neededval), SEEK_SET) < 0)
		fatal("/proc/self/exe: failed seeking to the DT_NEEDED string: %s", strerror(errno));
	for(i = 0; i < (int)sizeof(selflibcname)-1; i++){
		char c;

		if(read(fd, &c, 1) != 1)
			fatal("/proc/self/exe: failed reading the DT_NEEDED string: %s", strerror(errno));
		if(c == 0)
			break;
		selflibcname[i] = c;
	}
	selflibcname[i] = 0;

	close(fd);
	haveselfelf = 1;
}

static char *
findinterp(void)
{
	char *env;

	env = getenv("ALEF6LINTERP");
	if(env != NULL && env[0] != 0)
		return env;
	if(!haveselfelf)
		readselfelf();
	return selfinterp;
}

static char *
findlibcname(void)
{
	char *slash;

	if(libcpath != NULL) {
		slash = strrchr(libcpath, '/');
		return slash ? slash+1 : libcpath;
	}
	if(!haveselfelf)
		readselfelf();
	return selflibcname;
}

/*
 * Not every real libc symbol actually lives IN libc.so.6 itself - math
 * functions (pow, sin, exp, log, ...) are a real, confirmed example:
 * this system's own libc.so.6 doesn't export them at all, libm.so.6
 * does (glibc kept libm a separate library even after merging most of
 * what used to be libpthread/libdl/librt directly into libc itself).
 * Guessing "libm" by name would be exactly the kind of hardcoded,
 * platform-specific assumption this file already avoids for the
 * interpreter path and the libc SONAME itself - a different libc, or
 * a future glibc version, could easily place things differently.
 * Instead: ask the system's own real shared-library cache (`ldconfig
 * -p` - a real, already-present system tool, not code generation,
 * same "fine to use" reasoning as `ar`/`ranlib` elsewhere in this
 * build) for the full list of libraries it actually knows about, and
 * for each import still unresolved after libc.so.6, search that list
 * in order - reading each candidate's own REAL ELF section headers
 * (`.dynsym`/`.dynstr`, always present on a genuine system shared
 * library, unlike this project's own deliberately section-header-less
 * output - elf64.c's own note) - until one is found that actually
 * DEFINES (not just references) the symbol. Whichever libraries end
 * up actually used this way become this executable's own real
 * DT_NEEDED entries - one per distinct library, not a fixed count.
 */
typedef struct Ldconfigent Ldconfigent;
struct Ldconfigent
{
	char	*soname;
	char	*path;
};

enum { Maxldconfigents = 8192 };
static Ldconfigent ldconfigents[Maxldconfigents];
static int nldconfigents;
static int haveldconfig;

static void
loadldconfig(void)
{
	FILE *f;
	char line[4096];

	if(haveldconfig)
		return;
	haveldconfig = 1;

	f = popen("ldconfig -p", "r");
	if(f == NULL)
		fatal("failed running ldconfig -p: %s", strerror(errno));
	while(fgets(line, sizeof line, f) != NULL){
		char *paren, *arrow, *p, *soname, *path;

		if(line[0] != '\t')
			continue;
		paren = strchr(line, '(');
		arrow = strstr(line, "=> ");
		if(paren == NULL || arrow == NULL || arrow < paren)
			continue;

		p = paren;
		while(p > line+1 && p[-1] == ' ')
			p--;
		*p = 0;
		soname = strdup(line+1);

		path = arrow+3;
		p = path + strlen(path);
		while(p > path && (p[-1] == '\n' || p[-1] == '\r'))
			p--;
		*p = 0;
		path = strdup(path);

		if(nldconfigents >= Maxldconfigents)
			fatal("more than %d entries in ldconfig -p's own output "
				"(alef-ld's own internal limit)", Maxldconfigents);
		ldconfigents[nldconfigents].soname = soname;
		ldconfigents[nldconfigents].path = path;
		nldconfigents++;
	}
	pclose(f);
}

/* One system shared library this linker actually opened (lazily -
 * only libraries a real search reached, never all of ldconfig's own
 * thousands of entries) and read the real, exported (st_shndx !=
 * SHN_UNDEF - genuinely DEFINED there, not merely referenced)
 * dynamic-symbol names of, cached so a second, different missing
 * symbol never re-parses the same file's own section headers again. */
typedef struct Solib Solib;
struct Solib
{
	char	*soname;
	char	**syms;
	int	*symisobj;	/* parallel to syms[]: 1 if STT_OBJECT (a real data symbol - GLOB_DAT, not a callable stub), 0 otherwise */
	int	nsyms;
};

enum { Maxsolibs = 8192 };
static Solib solibs[Maxsolibs];
static int nsolibs;

/*
 * Reads `path`'s own REAL section headers (not the program headers
 * this whole file otherwise deals in - a real shared library's own
 * SHT_DYNSYM section, and the SHT_STRTAB section its own sh_link
 * names, are what a real system .so always carries, precisely so
 * tools like this one can read it back without needing to understand
 * its own hash table format at all) and returns every symbol name it
 * genuinely DEFINES (skips a plain reference/import - st_shndx ==
 * SHN_UNDEF - exactly the "not really exported from here" case).
 * Also returns each one's own real `st_info` type (STT_OBJECT vs
 * everything else, `*outisobj`, parallel to `*outsyms`) - findlibrary-
 * for()'s own note has the full story on why: a real shared library
 * (unlike this project's own obj6 format) already KNOWS, per symbol,
 * whether it's a callable function or a plain data object, so nothing
 * needs to keep guessing/allowlisting that by NAME at the call site.
 */
static void
readsoexports(char *path, char ***outsyms, int **outisobj, int *outn)
{
	unsigned char ehdr[64], shdr[64];
	unsigned char *dynsym, *dynstr;
	uint64_t shoff, dynsymoff, dynsymsize, dynsymentsize, dynstroff;
	int shnum, dynsymlink, i, fd;
	char **syms;
	int *isobj;
	int nsyms, cap;

	fd = open(path, O_RDONLY);
	if(fd < 0)
		fatal("'%s': %s", path, strerror(errno));
	if(read(fd, ehdr, sizeof ehdr) != sizeof ehdr || memcmp(ehdr, "\x7f""ELF", 4) != 0)
		fatal("'%s': not a valid ELF64 shared library", path);
	shoff = get64(ehdr+40);
	shnum = get16(ehdr+60);

	dynsymoff = 0; dynsymsize = 0; dynsymentsize = 24; dynsymlink = -1;
	for(i = 0; i < shnum; i++){
		if(lseek(fd, (long)(shoff + (uint64_t)i*64), SEEK_SET) < 0 ||
		   read(fd, shdr, sizeof shdr) != sizeof shdr)
			fatal("'%s': failed reading section headers: %s", path, strerror(errno));
		if(get32(shdr+4) == 11 /* SHT_DYNSYM */){
			dynsymoff = get64(shdr+24);
			dynsymsize = get64(shdr+32);
			dynsymlink = (int)get32(shdr+40);
			dynsymentsize = get64(shdr+56);
			break;
		}
	}
	if(dynsymlink < 0){
		close(fd);
		*outsyms = NULL; *outisobj = NULL; *outn = 0;
		return;
	}
	if(lseek(fd, (long)(shoff + (uint64_t)dynsymlink*64), SEEK_SET) < 0 ||
	   read(fd, shdr, sizeof shdr) != sizeof shdr)
		fatal("'%s': failed reading the dynstr section header: %s", path, strerror(errno));
	dynstroff = get64(shdr+24);

	dynsym = xmalloc((long)dynsymsize);
	if(lseek(fd, (long)dynsymoff, SEEK_SET) < 0 ||
	   read(fd, dynsym, (long)dynsymsize) != (long)dynsymsize)
		fatal("'%s': failed reading .dynsym: %s", path, strerror(errno));
	dynstr = xmalloc((long)get64(shdr+32));
	if(lseek(fd, (long)dynstroff, SEEK_SET) < 0 ||
	   read(fd, dynstr, (long)get64(shdr+32)) != (long)get64(shdr+32))
		fatal("'%s': failed reading .dynstr: %s", path, strerror(errno));
	close(fd);

	cap = (int)(dynsymsize/dynsymentsize);
	syms = xmalloc((long)cap * (long)sizeof(char*));
	isobj = xmalloc((long)cap * (long)sizeof(int));
	nsyms = 0;
	for(i = 0; i < cap; i++){
		unsigned char *sym;
		uint32_t nameoff;
		uint16_t shndx;

		sym = dynsym + (uint64_t)i*dynsymentsize;
		nameoff = get32(sym);
		shndx = get16(sym+6);
		if(shndx == 0 /* SHN_UNDEF */ || nameoff == 0)
			continue;
		syms[nsyms] = strdup((char*)dynstr+nameoff);
		isobj[nsyms] = (sym[4] & 0xf) == 1 /* STT_OBJECT */;
		nsyms++;
	}
	free(dynsym);
	free(dynstr);
	*outsyms = syms;
	*outisobj = isobj;
	*outn = nsyms;
}

/*
 * Like solibhas(), but also reports whether `name` is a real data
 * symbol there (STT_OBJECT - readsoexports()'s own note) - used
 * instead of a hardcoded per-NAME allowlist to decide whether an
 * unresolved reference needs a GLOB_DAT (plain data) or JUMP_SLOT
 * (callable stub) import.
 */
static int
solibhasobj(Solib *so, char *name, int *isobj)
{
	int i;

	for(i = 0; i < so->nsyms; i++)
		if(strcmp(so->syms[i], name) == 0){
			*isobj = so->symisobj[i];
			return 1;
		}
	return 0;
}

static Solib *
opensolib(char *soname, char *path)
{
	Solib *so;

	if(nsolibs >= Maxsolibs)
		fatal("more than %d shared libraries opened while resolving "
			"dynamic imports (alef-ld's own internal limit)", Maxsolibs);
	so = &solibs[nsolibs++];
	so->soname = soname;
	readsoexports(path, &so->syms, &so->symisobj, &so->nsyms);
	return so;
}

/*
 * Which real system shared library actually DEFINES `name` - libc
 * itself first (already this executable's own baseline dependency,
 * findlibcname()'s own note, and where the overwhelming majority of
 * real imports live), then every OTHER library `ldconfig -p` knows
 * about, in whatever order it listed them, stopping at the first
 * real match - lazily opening (and, once opened, caching) each
 * candidate only as an actual search reaches it, never all of them
 * up front. NULL if no cached-or-searched library defines it at all.
 */
static char *
findlibraryfor(char *name, int *outisobj)
{
	int i;
	static int openedextralibs, openedlibc;

	/* `-extralib`'s own note (above) has the full story - opened once,
	 * checked before anything else: an explicitly-given library's own
	 * symbols should win over a same-named one some unrelated system
	 * library might otherwise happen to also export. A dedicated
	 * one-shot flag, not the pre-existing `nsolibs == 0` check just
	 * below - opening this FIRST would otherwise make `nsolibs` non-
	 * zero before that check ever runs, silently skipping libc's own
	 * priority seeding for the rest of this link. */
	if(!openedextralibs){
		openedextralibs = 1;
		for(i = 0; i < nextralibs; i++)
			opensolib(extralibsoname[i], extralibpath[i]);
	}
	for(i = 0; i < nsolibs; i++)
		if(solibhasobj(&solibs[i], name, outisobj))
			return solibs[i].soname;

	/* Seed libc itself as the FIRST real candidate, once: it's
	 * already this executable's own unconditional dependency, and
	 * where the overwhelming majority of real imports actually live
	 * - worth checking before ever falling through to a full
	 * ldconfig-driven search. Resolved to a real path the exact same
	 * way any other candidate is (a soname match in ldconfig's own
	 * list), no special-casing beyond search ORDER. */
	if(!openedlibc){
		openedlibc = 1;
		if(libcpath != NULL)
			opensolib(findlibcname(), libcpath);
		else {
			loadldconfig();
			for(i = 0; i < nldconfigents; i++)
				if(strcmp(ldconfigents[i].soname, findlibcname()) == 0){
					opensolib(ldconfigents[i].soname, ldconfigents[i].path);
					break;
				}
		}
	}

	for(i = 0; i < nsolibs; i++)
		if(solibhasobj(&solibs[i], name, outisobj))
			return solibs[i].soname;

	/* A shared object depends only on what its link line names (and
	 * libc): anything else it uses - a Lua module's lua_* - comes from
	 * whoever loads it, not from some library that happens to export
	 * the same name (a second, other-version Lua runtime). */
	if(shared)
		return NULL;

	loadldconfig();
	for(i = 0; i < nldconfigents; i++){
		int j, alreadyopen;

		alreadyopen = 0;
		for(j = 0; j < nsolibs; j++)
			if(strcmp(solibs[j].soname, ldconfigents[i].soname) == 0){
				alreadyopen = 1;
				break;
			}
		if(alreadyopen)
			continue;
		if(solibhasobj(opensolib(ldconfigents[i].soname, ldconfigents[i].path), name, outisobj))
			return ldconfigents[i].soname;
	}
	return NULL;
}

typedef struct Dynimport Dynimport;
struct Dynimport
{
	char	*name;
	int	isfunc;	/* 1: CALL target, gets a PLT-style stub. 0: plain data read (stdin/stdout/stderr only). */
	char	*fromlib;/* the real system shared library that actually defines this symbol - findlibraryfor()'s own note */
	long	gotoff;	/* this import's own GOT slot, byte offset within the dynamic-structures blob appended after data[] */
	long	stuboff;/* isfunc only: this import's own PLT-style stub, byte offset within code[] (appended after every real function) */
	long	agotoff;/* isfunc: a .got entry (R_X86_64_GLOB_DAT) holding the function's
			 * real address, for code taking it (RelGotPCRel32), -1 if none */
	int	istls;	/* a thread-local variable: its GOT entry holds the offset from the
			 * thread pointer (R_X86_64_TPOFF64), its .dynsym type STT_TLS */
	int	preempt;/* -shared: a function this object defines and exports, called through
			 * its PLT entry so a definition loaded first (the executable's) wins */
};

enum { Maxdynimports = 1024 };
static Dynimport dynimports[Maxdynimports];
static int ndynimports;

static Dynimport *
finddynimport(char *name)
{
	int i;

	for(i = 0; i < ndynimports; i++)
		if(strcmp(dynimports[i].name, name) == 0)
			return &dynimports[i];
	return NULL;
}

static void
adddynimport(char *name, int isfunc)
{
	char *lib;
	int isobj;

	if(finddynimport(name) != NULL)
		return;
	if(ndynimports >= Maxdynimports)
		fatal("more than %d dynamic imports (alef-ld's own internal limit)", Maxdynimports);
	lib = findlibraryfor(name, &isobj);
	if(lib == NULL && !shared)
		fatal("symbol '%s' isn't defined by any real shared library this "
			"system's own ldconfig knows about", name);
	dynimports[ndynimports].name = name;
	dynimports[ndynimports].isfunc = isfunc;
	dynimports[ndynimports].fromlib = lib;
	dynimports[ndynimports].gotoff = -1;
	dynimports[ndynimports].stuboff = -1;
	dynimports[ndynimports].preempt = 0;
	dynimports[ndynimports].istls = 0;
	dynimports[ndynimports].agotoff = -1;
	ndynimports++;
}

/*
 * Simple SysV ELF hash (the algorithm the ELF spec itself documents,
 * `.hash` section - `ld.so` needs SOME real hash table to look a
 * symbol up by name at all; the newer, faster GNU `.gnu.hash` variant
 * would work too but is real extra complexity - a real linker's own
 * "optional accelerator", not a correctness requirement - this one,
 * universally supported, is the simpler, safer choice here).
 */
static uint32_t
elfhash(char *name)
{
	uint32_t h, g;

	h = 0;
	while(*name){
		h = (h << 4) + (unsigned char)*name++;
		g = h & 0xf0000000;
		if(g)
			h ^= g >> 24;
		h &= ~g;
	}
	return h;
}

/* Where the dynamic-structures blob (GOT/dynsym/dynstr/hash/rela.plt/
 * rela.dyn/dynamic) starts - the ORIGINAL datalen, before it's
 * appended - set once, right before building it, read by
 * resolvesym()'s own dynamic-import branch below (a data import's
 * own "address" IS its GOT slot's real address, in this blob). */
static long dynblobbase;

/*
 * -pie: an ET_DYN executable (elf64.h's elf64pie). Every absolute
 * address the image holds - only 8-byte pointers in writable data are
 * allowed (checkpie()) - gets an R_X86_64_RELATIVE in .rela.dyn, after
 * the GLOB_DAT entries: `nrelative` of them, the first at `relativeoff`
 * within the dynamic blob, filled in while relocations are applied.
 */
static int pie;
static long nrelative, relativeoff;

/*
 * -pie without -d (a static PIE): no ld.so, so the start code relocates
 * the image itself. The linker lays the R_X86_64_RELATIVE entries out
 * in .data at `relatab` - one 8-byte word holding relatab's own link-
 * time address (__alef_rela_base: the start code compares it with
 * where it finds that word at run time to get the load bias), then the
 * entries (__alef_rela_start..__alef_rela_end). Every other link
 * defines an empty range, so the same start code is a no-op there.
 */
static long relatab = -1;
static long staticdyn = -1;	/* static PIE: its minimal .dynamic, a data[] offset */

/*
 * -shared: an ET_DYN shared object - no interpreter, no start code, no
 * main. Every global symbol the inputs define, unless hidden, is
 * exported through .dynsym (`dynexports`, after the imports; their
 * values are filled in once BSS addresses are final). References
 * inside the object bind to its own definitions at link time (as with
 * -Bsymbolic). Symbols defined nowhere are left to the loader.
 */
typedef struct Dynexport Dynexport;
struct Dynexport
{
	char	*name;
	int	isfunc;
	int	weak;
	long	size;
	int	section;	/* Obj6Code/..., for st_shndx */
	int	protected_;	/* visibility protected: exported, never interposed */
	long	gotoff;		/* GOT slot (GLOB_DAT against itself) when reached
				 * through the GOT, else -1 - see markexportgot() */
};
enum { Maxdynexports = 8192 };
static Dynexport dynexports[Maxdynexports];
static int ndynexports;
static long dynsymblob;		/* .dynsym's offset within the dynamic blob */
static long initarray, initarraysz, finiarray, finiarraysz;	/* DT_INIT/FINI_ARRAY */
static int dynhasrodata;	/* -shared: the output has .rodata (shifts section numbers) */

/*
 * A Reloc's own target address - resolvesym() (unchanged: this
 * project's own files first, the cross-file global table second),
 * extended with a THIRD, last-resort lookup: a dynamic import
 * (`dynamic` mode only - `finddynimport()` never has any entries
 * otherwise, so this is a no-op either way when `-d` wasn't given).
 * A function import resolves to its own PLT-style STUB (the CALL
 * itself stays a plain rel32, unchanged - see this file's own header
 * on why); a data import resolves to its own GOT SLOT's real address
 * (native.c's own matching code dereferences it itself - same note).
 */
static long
resolvesym(Objfile *f, char *name, long hdrsz)
{
	Obj6Sym *s;
	Globalsym *g;
	Dynimport *d;

	s = findsymlocal(f, name);
	if(s != NULL) {
		/* a weak local definition yields to whichever definition won
		 * the global table (a strong one elsewhere, or itself). */
		if(s->weak && (g = findglobalsym(name)) != NULL)
			return g->addr;
		return (long)(s->section == Obj6Code
			? (uint64_t)elf64base + (uint64_t)hdrsz + (uint64_t)f->codebase
			: (s->section == Obj6Rodata
				? seg_rodata_base + (uint64_t)f->rodatabase
				: seg_data_base + (uint64_t)objdatabase(f, s->section)))
			+ s->offset;
	}

	g = findglobalsym(name);
	if(g != NULL)
		return g->addr;

	d = finddynimport(name);
	if(d != NULL)
		return d->isfunc ? (long)(elf64base + hdrsz + d->stuboff)
			: (long)(seg_data_base + dynblobbase + d->gotoff);

	fatal("undefined symbol '%s', referenced in '%s'", name, f->name);
	return 0;
}

/*
 * The hand-written `_start` this project's own dynamic executables
 * use (`entryoff` in elf64writedyn() - NOT `main` directly): the real
 * kernel entry contract (argc/argv/envp/auxv all reachable from the
 * initial RSP - System V ABI) needs translating into a real call to
 * `__libc_start_main` (itself just another dynamic import - real
 * glibc's own actual startup/atexit/TLS machinery lives there, not
 * here) - copied, instruction for instruction, from this exact
 * system's own real `/usr/lib/crt1.o` (`objdump -d`), the file every
 * `cc`-linked non-static executable already uses for precisely this -
 * only the two RIP-relative operands (`main`'s own real address - a
 * direct LEA, no GOT indirection needed at all: it's THIS project's
 * own function, always at a real, known, fixed address by the time
 * this runs; `__libc_start_main`'s own GOT slot - an indirect CALL
 * through it, same as any other dynamic import, just referenced
 * directly here instead of through a separate PLT-style stub, since
 * this whole sequence is hand-assembled anyway) are computed instead
 * of copied verbatim. `endbr64` (real crt1.o's own first instruction)
 * is deliberately omitted: it exists for CET/IBT indirect-branch
 * protection, opt-in per-binary via a `GNU_PROPERTY` note section
 * this project never emits - without one, the kernel never treats
 * this binary as CET-enabled at all, so its absence is inert, not a
 * bug.
 *
 *   xor ebp, ebp                31 ed
 *   mov r9, rdx                 49 89 d1
 *   pop rsi                     5e
 *   mov rdx, rsp                48 89 e2
 *   and rsp, -16                48 83 e4 f0
 *   push rax                    50
 *   push rsp                    54
 *   xor r8d, r8d                45 31 c0
 *   xor ecx, ecx                31 c9
 *   lea rdi, [rip+main]         48 8d 3d <disp32>
 *   call [rip+GOT(__libc_start_main)]  ff 15 <disp32>
 *   hlt                         f4
 */
enum { Startstubsize = 34 };
enum { Lazyplt0size = 16, Lazypltsize = 16 };	/* -shared: PLT0, one entry */

static void
buildstartstub(unsigned char *buf, long stubaddr, long mainaddr, long libcstartmaingot)
{
	static unsigned char fixed[20] = {
		0x31, 0xed,				/* xor ebp,ebp */
		0x49, 0x89, 0xd1,			/* mov r9,rdx */
		0x5e,					/* pop rsi */
		0x48, 0x89, 0xe2,			/* mov rdx,rsp */
		0x48, 0x83, 0xe4, 0xf0,			/* and rsp,-16 */
		0x50,					/* push rax */
		0x54,					/* push rsp */
		0x45, 0x31, 0xc0,			/* xor r8d,r8d */
		0x31, 0xc9,				/* xor ecx,ecx */
	};

	memcpy(buf, fixed, sizeof fixed);
	buf[20] = 0x48; buf[21] = 0x8d; buf[22] = 0x3d;	/* lea rdi,[rip+disp32] */
	put32(buf+23, (uint32_t)(mainaddr - (stubaddr + 27)));
	buf[27] = 0xff; buf[28] = 0x15;			/* call [rip+disp32] */
	put32(buf+29, (uint32_t)(libcstartmaingot - (stubaddr + 33)));
	buf[33] = 0xf4;						/* hlt */
}

/*
 * -shared: every global, non-hidden definition, once per name, with a
 * size - the object's own when it recorded one (variables), else the
 * distance to the next symbol of its object's section or to the
 * section's end (functions); an executable copying a variable needs it.
 */
static void
collectexports(void)
{
	int i, j, k, dup;

	for(i = 0; i < nobjfiles; i++){
		Objfile *f = &objfiles[i];

		for(j = 0; j < f->nsyms; j++){
			Obj6Sym *y = &f->syms[j];
			long end, len;

			if(!y->global || y->visibility == Obj6Hidden ||
			   y->section == Obj6Tdata || y->section == Obj6Tbss)
				continue;
			dup = 0;
			for(k = 0; k < ndynexports && !dup; k++)
				dup = strcmp(dynexports[k].name, y->name) == 0;
			if(dup)
				continue;
			if(ndynexports >= Maxdynexports)
				fatal("more than %d exported symbols", Maxdynexports);
			switch(y->section){
			case Obj6Code: len = f->codelen; break;
			case Obj6Data: len = f->datalen; break;
			case Obj6Bss: len = f->bsslen; break;
			case Obj6Rodata: len = f->rodatalen; break;
			case Obj6Init: len = f->initlen; break;
			case Obj6Fini: len = f->finilen; break;
			default: len = y->offset; break;
			}
			end = len;
			for(k = 0; k < f->nsyms; k++)
				if(f->syms[k].section == y->section && f->syms[k].offset > y->offset &&
				   f->syms[k].offset < end)
					end = f->syms[k].offset;
			dynexports[ndynexports].name = y->name;
			dynexports[ndynexports].isfunc = y->section == Obj6Code;
			dynexports[ndynexports].weak = y->weak;
			dynexports[ndynexports].section = y->section;
			dynexports[ndynexports].protected_ = y->visibility == Obj6Protected;
			dynexports[ndynexports].gotoff = -1;
			dynexports[ndynexports].size = y->size > 0 ? y->size :
				end > y->offset ? end - y->offset : 0;
			ndynexports++;
		}
	}
}

static Dynexport *
finddynexport(char *name)
{
	int i;

	for(i = 0; i < ndynexports; i++)
		if(strcmp(dynexports[i].name, name) == 0)
			return &dynexports[i];
	return NULL;
}

/*
 * -shared: an exported variable the code reaches through the GOT
 * (-fPIC: it may be copied into the executable, and then that copy is
 * the one everybody must use) keeps a real GOT slot, bound by ld.so
 * with an R_X86_64_GLOB_DAT against the export itself, instead of
 * having the load relaxed to a `lea` of this object's own copy.
 * Returns how many slots that takes (0 unless -shared).
 */
static long
markexportgot(void)
{
	int i, j;
	long n;
	Dynexport *e;

	n = 0;
	for(i = 0; i < nobjfiles; i++)
		for(j = 0; j < objfiles[i].nrelocs; j++)
			if(objfiles[i].relocs[j].type == RelGotPCRel32 &&
			   (e = finddynexport(objfiles[i].relocs[j].name)) != NULL &&
			   !e->isfunc && e->gotoff == -1){
				e->gotoff = -2;	/* slot assigned by builddynblob() */
				n++;
			}
	return n;
}

/*
 * -version-script: the export lists of a GNU linker version script -
 * `{ global: a; b*; local: *; };`, possibly inside named version nodes.
 * A symbol matched by a `global:` pattern stays exported; one matched
 * only by a `local:` pattern is dropped; the rest keep their
 * visibility. There is no symbol versioning: node names are ignored,
 * with a warning.
 */
enum { Maxvspatterns = 4096 };
static char *vsglobal[Maxvspatterns], *vslocal[Maxvspatterns];
static int nvsglobal, nvslocal;

static int
vsmatch(char **pat, int npat, char *name)
{
	int i;

	for(i = 0; i < npat; i++)
		if(fnmatch(pat[i], name, 0) == 0)
			return 1;
	return 0;
}

static void
readversionscript(char *path)
{
	long n, i;
	char *text, *tok, *p, *e;
	int local = 0, depth = 0, warned = 0;

	text = (char*)readfile(path, &n);
	text = realloc(text, n + 1);
	if(text == NULL)
		fatal("out of memory (version script)");
	text[n] = 0;
	/* comments: # to end of line, and C style */
	for(i = 0; i < n; i++){
		if(text[i] == '#')
			while(i < n && text[i] != '\n')
				text[i++] = ' ';
		else if(text[i] == '/' && i + 1 < n && text[i+1] == '*'){
			while(i < n && !(text[i] == '*' && i + 1 < n && text[i+1] == '/'))
				text[i++] = ' ';
			if(i + 1 < n)
				text[i] = text[i+1] = ' ';
		}
	}
	for(p = text; *p; ){
		while(*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
			p++;
		if(*p == 0)
			break;
		if(*p == '{' || *p == '}' || *p == ';'){
			if(*p == '{')
				depth++;
			else if(*p == '}'){
				depth--;
				local = 0;
			}
			p++;
			continue;
		}
		for(e = p; *e && !strchr(" \t\n\r{};", *e); e++)
			;
		tok = xmalloc(e - p + 1);
		memcpy(tok, p, e - p);
		tok[e - p] = 0;
		p = e;
		if(depth == 0){
			if(!warned)
				fprintf(stderr, "%s: warning: %s: version node '%s' ignored "
					"(no symbol versioning)\n", argv0, path, tok);
			warned = 1;
			continue;
		}
		if(strcmp(tok, "global:") == 0 || strcmp(tok, "local:") == 0){
			local = tok[0] == 'l';
			continue;
		}
		if(strcmp(tok, "extern") == 0)
			fatal("%s: 'extern' language blocks are not supported", path);
		if(local ? nvslocal >= Maxvspatterns : nvsglobal >= Maxvspatterns)
			fatal("%s: too many patterns", path);
		if(local)
			vslocal[nvslocal++] = tok;
		else
			vsglobal[nvsglobal++] = tok;
	}
	if(depth != 0)
		fatal("%s: unbalanced braces", path);
}

/* -version-script: drop the exports it makes local. */
static void
versionfilter(void)
{
	int i, k;

	readversionscript(versionscript);
	for(i = k = 0; i < ndynexports; i++)
		if(vsmatch(vsglobal, nvsglobal, dynexports[i].name) ||
		   !vsmatch(vslocal, nvslocal, dynexports[i].name))
			dynexports[k++] = dynexports[i];
	ndynexports = k;
}

/*
 * -shared: calls into an exported function of default visibility (the
 * compiler emits them as PLT calls, RelPlt32) go through a PLT entry of
 * their own - an import of the same name, which ld.so binds to the
 * first definition in lookup order: the executable's, a preloaded
 * library's, or this object's own export.
 */
static void
markexportplt(void)
{
	int i, j;
	Dynexport *e;
	Dynimport *d;

	for(i = 0; i < nobjfiles; i++)
		for(j = 0; j < objfiles[i].nrelocs; j++){
			char *name = objfiles[i].relocs[j].name;

			if(objfiles[i].relocs[j].type != RelPlt32 ||
			   (e = finddynexport(name)) == NULL || !e->isfunc || e->protected_ ||
			   finddynimport(name) != NULL)
				continue;
			if(ndynimports >= Maxdynimports)
				fatal("more than %d dynamic imports (alef-ld's own internal limit)", Maxdynimports);
			d = &dynimports[ndynimports++];
			d->name = name;
			d->isfunc = 1;
			d->fromlib = NULL;
			d->gotoff = -1;
			d->stuboff = -1;
			d->preempt = 1;
			d->istls = 0;
			d->agotoff = -1;
		}
}

/*
 * An imported function whose address the code loads through the GOT
 * (RelGotPCRel32 - position-independent code taking `&f`) gets a .got
 * entry bound by R_X86_64_GLOB_DAT: the real address, the same one a
 * pointer to it in data receives (R_X86_64_64), so the two compare
 * equal. Returns how many (they are numbered -2 until placed).
 */
static long
markfuncaddrgot(void)
{
	int i, j;
	long n;
	Dynimport *d;

	n = 0;
	for(i = 0; i < nobjfiles; i++)
		for(j = 0; j < objfiles[i].nrelocs; j++)
			if(objfiles[i].relocs[j].type == RelGotPCRel32 &&
			   !symfound(&objfiles[i], objfiles[i].relocs[j].name) &&
			   (d = finddynimport(objfiles[i].relocs[j].name)) != NULL &&
			   d->isfunc && d->agotoff == -1){
				d->agotoff = -2;
				n++;
			}
	return n;
}

/*
 * -shared: a thread-local variable of this object reached initial-exec
 * (RelGotTpoff32) keeps a GOT entry holding its offset from the thread
 * pointer, which only ld.so knows - it places the object's TLS block:
 * R_X86_64_TPOFF64 with no symbol, the addend being the variable's
 * offset within the block (filled in with the other relocations).
 */
typedef struct Tlsgot Tlsgot;
struct Tlsgot
{
	char	*name;
	long	gotoff;		/* in the dynamic blob */
	long	relaoff;	/* its .rela.dyn entry, in the dynamic blob */
};
static Tlsgot *tlsgots;
static long ntlsgots;

static Tlsgot *
findtlsgot(char *name)
{
	long i;

	for(i = 0; i < ntlsgots; i++)
		if(strcmp(tlsgots[i].name, name) == 0)
			return &tlsgots[i];
	return NULL;
}

static long
marktlsgot(void)
{
	int i, j;

	ntlsgots = 0;
	for(i = 0; i < nobjfiles; i++)
		for(j = 0; j < objfiles[i].nrelocs; j++){
			char *name = objfiles[i].relocs[j].name;

			if(objfiles[i].relocs[j].type != RelGotTpoff32 ||
			   !symfound(&objfiles[i], name) || findtlsgot(name) != NULL)
				continue;
			tlsgots = realloc(tlsgots, (ntlsgots + 1) * sizeof tlsgots[0]);
			if(tlsgots == NULL)
				fatal("out of memory (TLS GOT)");
			tlsgots[ntlsgots].name = name;
			tlsgots[ntlsgots].gotoff = -1;
			tlsgots[ntlsgots].relaoff = -1;
			ntlsgots++;
		}
	return ntlsgots;
}

/* -shared: the exports' final addresses, into the .dynsym copy in data[]. */
static void
fillexports(unsigned char *data)
{
	int i;

	for(i = 0; i < ndynexports; i++){
		Globalsym *g = findglobalsym(dynexports[i].name);

		if(g == NULL)
			fatal("internal: exported '%s' has no address", dynexports[i].name);
		put64(data + dynblobbase + dynsymblob + 24*(1+ndynimports+i) + 8, (uint64_t)g->addr);
	}
}

/* Whether any input object has a relocation against `name`. */
static int
objfilesreference(char *name)
{
	int i, j;

	for(i = 0; i < nobjfiles; i++)
		for(j = 0; j < objfiles[i].nrelocs; j++)
			if(strcmp(objfiles[i].relocs[j].name, name) == 0)
				return 1;
	return 0;
}

/*
 * -pie: nothing in the image may hold an absolute address the loader
 * cannot fix up. An 8-byte pointer in writable data becomes an
 * R_X86_64_RELATIVE (counted into `nrelative`); any other absolute
 * relocation - a 32-bit absolute in code from an object compiled
 * without -fPIE, or a pointer inside code or .rodata, which stay read-
 * only - is refused, naming the object and the symbol.
 */
static void
checkpie(void)
{
	static char *secname[] = { "code", "data", "bss", "init", "fini", "rodata", "tdata", "tbss" };
	int i, j;

	nrelative = 0;
	for(i = 0; i < nobjfiles; i++){
		Objfile *f = &objfiles[i];

		for(j = 0; j < f->nrelocs; j++){
			Obj6Reloc *r = &f->relocs[j];
			char *sec = r->section >= 0 && r->section < 8 ? secname[r->section] : "?";

			switch(r->type){
			case RelPC32:
			case RelPCRel32:
			case RelGotPCRel32:
			case RelPlt32:
			case RelGotTpoff32:
			case RelRiscvJal:
			case RelRiscvBranch:
			case RelRiscvPcrelHi20:
			case RelRiscvPcrelLo12I:
				break;
			case RelTpoff32:
				if(shared)
					fatal("'%s': thread-local '%s' accessed local-exec, which only "
						"an executable can do (compile with -fPIC)", objdesc(f), r->name);
				break;
			case RelAbs64:
				if(r->section == Obj6Code || r->section == Obj6Rodata)
					fatal("'%s': absolute address of '%s' in read-only %s "
						"cannot be linked %s", objdesc(f), r->name, sec,
						shared ? "-shared" : "-pie");
				nrelative++;
				break;
			default:
				fatal("'%s': absolute reference to '%s' in %s cannot be linked %s%s",
					objdesc(f), r->name, sec, shared ? "-shared" : "-pie",
					f->picmode == Obj6Nopic ? " (object not compiled with -fPIE/-fPIC)" : "");
			}
		}
	}
}

/*
 * Builds the complete dynamic-structures blob appended after this
 * program's own real `data[0..datalen)` - GOT (`.got.plt`: 3 reserved
 * slots real toolchains always leave room for, even though `ld.so`
 * never touches slots 1/2 under `DF_1_NOW` - see this file's own
 * header - plus one 8-byte slot per FUNCTION import, in `dynimports[]`
 * order; `.got`: one slot per DATA import, same order), `.dynsym`
 * (index 0 reserved/null, one `STB_GLOBAL`+`STT_FUNC`/`STT_NOTYPE`
 * entry per import after that - `st_shndx=SHN_UNDEF`, `st_value=0`:
 * everything about WHERE these really live is `ld.so`'s own job, not
 * this file's), `.dynstr`, a SysV `.hash`, `.rela.plt` (one
 * `R_X86_64_JUMP_SLOT` per FUNCTION import), `.rela.dyn` (one
 * `R_X86_64_GLOB_DAT` per DATA import), and `.dynamic` itself (the
 * tagged array `PT_DYNAMIC` points at - `elf64writedyn()`'s own
 * `dynoff` parameter is this blob's own `dynamicoff`, returned via
 * `*outdynoff`). Also fills in every `dynimports[].gotoff`, needed by
 * `resolvesym()`'s own dynamic-import branch (called AFTER this, from
 * the real reloc-patching pass) and by `buildstartstub()`'s own
 * `__libc_start_main` lookup.
 */
static unsigned char *
builddynblob(long *outbloblen, long *outdynoff)
{
	long nfunc, ndata, nexpgot, ntls, nfaddr, i, fi, di;
	long gotpltoff, gotpltsize, gotoff, gotsize;
	long dynsymoff, dynsymsize, dynstroff, dynstrsize;
	long hashoff, hashsize, nbucket, nchain;
	long relapltoff, relapltsize, reladynoff, reladynsize;
	long dynamicoff, dynamicsize, bloblen;
	unsigned char *blob;
	long *bucket, *chain;
	long off, symidx;
	char *neededlibs[Maxdynimports];
	long neededliboff[Maxdynimports];
	long nneededlibs;
	long runpathoff, sonameoff;

	nfunc = 0; ndata = 0;
	for(i = 0; i < ndynimports; i++)
		if(dynimports[i].isfunc)
			nfunc++;
		else
			ndata++;

	/* Every DISTINCT real library at least one import actually comes
	 * from (findlibraryfor()'s own note) - deduplicated, in first-use
	 * order: this executable's own real DT_NEEDED list, one entry
	 * per library, not the single hardcoded "libc.so.6" this used to
	 * be before a real symbol (pow - lmathlib.c's own real trigger,
	 * unmodified Lua 5.4) turned up living somewhere else entirely. */
	nneededlibs = 0;
	for(i = 0; i < ndynimports; i++){
		int j, already;

		if(dynimports[i].fromlib == NULL)	/* -shared: left to the loader */
			continue;
		already = 0;
		for(j = 0; j < nneededlibs; j++)
			if(strcmp(neededlibs[j], dynimports[i].fromlib) == 0){
				already = 1;
				break;
			}
		if(!already)
			neededlibs[nneededlibs++] = dynimports[i].fromlib;
	}

	/*
	 * -needed-runpath dir: DT_RUNPATH gains `dir` only when a library
	 * this object really depends on was given (-extralib) from there -
	 * a shared object built against the Alef runtime finds it again,
	 * one that never calls into it carries no search path.
	 */
	if(neededrunpath != NULL){
		size_t dl = strlen(neededrunpath);
		int k, e, use = 0;

		for(k = 0; k < nneededlibs && !use; k++)
			for(e = 0; e < nextralibs && !use; e++)
				if(strcmp(extralibsoname[e], neededlibs[k]) == 0 &&
				   strncmp(extralibpath[e], neededrunpath, dl) == 0 &&
				   extralibpath[e][dl] == '/' && strchr(extralibpath[e] + dl + 1, '/') == NULL)
					use = 1;
		if(use){
			if(runpath == NULL)
				runpath = neededrunpath;
			else{
				char *rp = xmalloc(strlen(runpath) + dl + 2);

				sprintf(rp, "%s:%s", neededrunpath, runpath);
				runpath = rp;
			}
		}
	}

	/*
	 * Layout within the dyn blob (appended after real .data). Every
	 * address ld.so reads through DT_* must satisfy the natural
	 * alignment of the structure it names — in particular Elf64_Rela
	 * and Elf64_Dyn are 8-byte, and an unaligned DT_JMPREL makes
	 * the host dynamic linker skip JUMP_SLOT application entirely
	 * (GOT stays NULL; first PLT call SIGSEGVs). Pad between
	 * variable-length pieces (.dynstr, .hash) so the next section
	 * starts aligned.
	 */
	gotpltoff = 0;
	gotpltsize = 24 + 8*nfunc;
	gotoff = gotpltoff + gotpltsize;
	nexpgot = shared ? markexportgot() : 0;
	ntls = shared ? marktlsgot() : 0;
	/* a fixed-address executable keeps the PLT stub as the canonical
	 * address (what a pointer in its data holds too) */
	nfaddr = pie ? markfuncaddrgot() : 0;
	gotsize = 8*(ndata + nexpgot + ntls + nfaddr);
	dynsymoff = gotoff + gotsize;			/* 8-aligned: GOT sizes are */
	dynsymsize = 24*(1+ndynimports+ndynexports);
	dynsymblob = dynsymoff;
	dynstroff = dynsymoff + dynsymsize;
	dynstrsize = 1;
	for(i = 0; i < ndynimports; i++)
		dynstrsize += strlen(dynimports[i].name) + 1;
	for(i = 0; i < nneededlibs; i++)
		dynstrsize += strlen(neededlibs[i]) + 1;
	for(i = 0; i < ndynexports; i++)
		dynstrsize += strlen(dynexports[i].name) + 1;
	if(outsoname != NULL)
		dynstrsize += strlen(outsoname) + 1;
	if(runpath != NULL)
		dynstrsize += strlen(runpath) + 1;
	hashoff = (dynstroff + dynstrsize + 3) & ~3L;	/* .hash: 4-byte words */
	nchain = 1 + ndynimports + ndynexports;
	nbucket = nchain > 0 ? nchain : 1;
	hashsize = 8 + 4*nbucket + 4*nchain;
	relapltoff = (hashoff + hashsize + 7) & ~7L;	/* Elf64_Rela */
	relapltsize = 24*nfunc;
	reladynoff = (relapltoff + relapltsize + 7) & ~7L;
	reladynsize = 24*(ndata + nexpgot + ntls + nfaddr + nrelative);
	relativeoff = reladynoff + 24*(ndata + nexpgot + ntls + nfaddr);
	dynamicoff = (reladynoff + reladynsize + 7) & ~7L;	/* Elf64_Dyn */
	/* Fixed tags: HASH/STRTAB/SYMTAB/STRSZ/SYMENT/PLTGOT/PLTRELSZ/
	 * PLTREL/JMPREL/FLAGS/FLAGS_1, plus RELA+RELASZ+RELAENT only when
	 * there is at least one GLOB_DAT, plus DT_NEEDED / DT_RUNPATH /
	 * DT_NULL. Omitting empty DT_RELA avoids pointing RELA at
	 * .dynamic itself (RELASZ=0) which some loaders mishandle. */
	{
		int ntags = 11 + nneededlibs + (runpath != NULL ? 1 : 0) + 1 +
			(outsoname != NULL ? 1 : 0) + (initarraysz > 0 ? 2 : 0) + (finiarraysz > 0 ? 2 : 0);
		if(reladynsize > 0)
			ntags += 3;	/* DT_RELA, DT_RELASZ, DT_RELAENT */
		dynamicsize = 16*ntags;
	}
	bloblen = dynamicoff + dynamicsize;

	blob = xmalloc(bloblen);
	memset(blob, 0, bloblen);

	/* GOT: assign every import's own slot now - needed below (dynsym
	 * doesn't care, but the caller's buildstartstub()/resolvesym()
	 * calls do). */
	fi = 0; di = 0;
	for(i = 0; i < ndynimports; i++){
		if(dynimports[i].isfunc){
			dynimports[i].gotoff = gotpltoff + 24 + 8*fi;
			fi++;
		}else{
			dynimports[i].gotoff = gotoff + 8*di;
			di++;
		}
	}
	for(i = 0; i < ndynexports; i++)
		if(dynexports[i].gotoff == -2)
			dynexports[i].gotoff = gotoff + 8*di++;
	for(i = 0; i < ntls; i++){
		tlsgots[i].gotoff = gotoff + 8*di;
		tlsgots[i].relaoff = reladynoff + 24*di;
		di++;
	}
	for(i = 0; i < ndynimports; i++)
		if(dynimports[i].agotoff == -2){
			unsigned char *rela = blob + reladynoff + 24*di;

			dynimports[i].agotoff = gotoff + 8*di;
			put64(rela+0, (uint64_t)(seg_data_base + dynblobbase + dynimports[i].agotoff));
			put64(rela+8, ((uint64_t)(1 + i) << 32) | R_X86_64_GLOB_DAT);
			put64(rela+16, 0);
			di++;
		}

	/* .dynsym + .dynstr (built together: dynstr's own offsets feed
	 * straight into each dynsym entry's own st_name). Index 0 is the
	 * mandatory reserved null symbol. */
	off = 1;	/* dynstr[0] is always the empty string */
	for(i = 0; i < ndynimports; i++){
		unsigned char *sym;
		long namelen;

		symidx = 1+i;
		sym = blob + dynsymoff + 24*symidx;
		put32(sym+0, (uint32_t)off);				/* st_name */
		sym[4] = (1<<4) | (dynimports[i].isfunc ? 2 : dynimports[i].istls ? 6 : 1);	/* st_info: STB_GLOBAL<<4 | STT_FUNC/STT_TLS/STT_OBJECT */
		sym[5] = 0;						/* st_other */
		sym[6] = 0; sym[7] = 0;				/* st_shndx: SHN_UNDEF */
		put64(sym+8, 0);					/* st_value */
		put64(sym+16, 0);					/* st_size */

		namelen = strlen(dynimports[i].name);
		memcpy(blob+dynstroff+off, dynimports[i].name, namelen);
		off += namelen + 1;
	}
	/* -shared: the exports, defined; st_value is set once every address
	 * is final (fillexports()). st_shndx names the real section (the
	 * section headers elf64writedynsyms() writes: .text, [.rodata],
	 * .data, .bss): a linker copying an object into an executable
	 * decides from it whether the copy must stay writable. */
	for(i = 0; i < ndynexports; i++){
		unsigned char *sym;
		long namelen;

		symidx = 1+ndynimports+i;
		sym = blob + dynsymoff + 24*symidx;
		put32(sym+0, (uint32_t)off);
		sym[4] = ((dynexports[i].weak ? 2 : 1)<<4) | (dynexports[i].isfunc ? 2 : 1);
		sym[5] = 0;
		{
			int sec = dynexports[i].section, shndx;

			shndx = sec == Obj6Code ? 1 :
				sec == Obj6Rodata ? 2 :
				sec == Obj6Bss ? 3 + dynhasrodata : 2 + dynhasrodata;
			sym[6] = (unsigned char)shndx; sym[7] = 0;
		}
		put64(sym+8, 0);
		put64(sym+16, (uint64_t)dynexports[i].size);

		namelen = strlen(dynexports[i].name);
		memcpy(blob+dynstroff+off, dynexports[i].name, namelen);
		off += namelen + 1;
	}

	/* Every distinct needed library's own real SONAME
	 * (findlibraryfor()'s own note on why each is discovered, never
	 * assumed) - each DT_NEEDED tag's own value, below, is one of
	 * these offsets. */
	for(i = 0; i < nneededlibs; i++){
		long namelen;

		neededliboff[i] = off;
		namelen = strlen(neededlibs[i]);
		memcpy(blob+dynstroff+off, neededlibs[i], namelen);
		off += namelen + 1;
	}

	/* `-extralib`'s own note (above) has the full story: literal
	 * `$ORIGIN` (ld.so's own token for "wherever the real executable
	 * itself lives"), so `libalefrt.so` is found at real runtime
	 * without needing it installed anywhere system-wide, or
	 * LD_LIBRARY_PATH set by whoever eventually runs this binary. */
	sonameoff = 0;
	if(outsoname != NULL){
		long namelen;

		sonameoff = off;
		namelen = strlen(outsoname);
		memcpy(blob+dynstroff+off, outsoname, namelen);
		off += namelen + 1;
	}

	runpathoff = 0;
	if(runpath != NULL){
		long namelen;

		runpathoff = off;
		namelen = strlen(runpath);
		memcpy(blob+dynstroff+off, runpath, namelen);
		off += namelen + 1;
	}

	/* .hash: SysV format (elfhash()'s own note). Symbol index 0
	 * (STN_UNDEF) never goes in any chain - standard construction,
	 * newest-first per bucket (order within a chain never matters for
	 * correctness, only which chain a name ends up in). */
	bucket = xmalloc(nbucket*sizeof(long));
	chain = xmalloc(nchain*sizeof(long));
	memset(bucket, 0, nbucket*sizeof(long));
	memset(chain, 0, nchain*sizeof(long));
	for(i = 0; i < ndynimports; i++){
		long h;

		symidx = 1+i;
		h = elfhash(dynimports[i].name) % nbucket;
		chain[symidx] = bucket[h];
		bucket[h] = symidx;
	}
	for(i = 0; i < ndynexports; i++){
		long h;

		symidx = 1+ndynimports+i;
		h = elfhash(dynexports[i].name) % nbucket;
		chain[symidx] = bucket[h];
		bucket[h] = symidx;
	}
	put32(blob+hashoff, (uint32_t)nbucket);
	put32(blob+hashoff+4, (uint32_t)nchain);
	for(i = 0; i < nbucket; i++)
		put32(blob+hashoff+8+4*i, (uint32_t)bucket[i]);
	for(i = 0; i < nchain; i++)
		put32(blob+hashoff+8+4*nbucket+4*i, (uint32_t)chain[i]);
	free(bucket); free(chain);

	/* .rela.plt / .rela.dyn: one entry per import, addend always 0
	 * (a plain "put the resolved symbol's own address here" - no
	 * symbol+offset addressing needed for a whole-function/whole-
	 * object import). */
	fi = 0; di = 0;
	for(i = 0; i < ndynimports; i++){
		unsigned char *rela;
		uint64_t info;

		symidx = 1+i;
		if(dynimports[i].isfunc){
			rela = blob + relapltoff + 24*fi;
			info = ((uint64_t)symidx << 32) | R_X86_64_JUMP_SLOT;
			put64(rela+0, (uint64_t)(seg_data_base + dynblobbase + dynimports[i].gotoff));
			put64(rela+8, info);
			put64(rela+16, 0);
			fi++;
		}else{
			rela = blob + reladynoff + 24*di;
			info = ((uint64_t)symidx << 32) |
				(dynimports[i].istls ? R_X86_64_TPOFF64 : R_X86_64_GLOB_DAT);
			put64(rela+0, (uint64_t)(seg_data_base + dynblobbase + dynimports[i].gotoff));
			put64(rela+8, info);
			put64(rela+16, 0);
			di++;
		}
	}
	for(i = 0; i < ndynexports; i++){
		unsigned char *rela;

		if(dynexports[i].gotoff < 0)
			continue;
		rela = blob + reladynoff + 24*di++;
		put64(rela+0, (uint64_t)(seg_data_base + dynblobbase + dynexports[i].gotoff));
		put64(rela+8, ((uint64_t)(1 + ndynimports + i) << 32) | R_X86_64_GLOB_DAT);
		put64(rela+16, 0);
	}

	/* .dynamic: the tagged array PT_DYNAMIC points at - every address
	 * here is seg_data_base + dynblobbase + <offset within this
	 * blob> (dynblobbase: where THIS blob itself starts within the
	 * program's own overall data[] - 0 only for a program with no
	 * real global data of its own; see main()'s own note on why this
	 * has to be set before this function ever runs). DF_BIND_NOW
	 * (FLAGS) and
	 * DF_1_NOW (FLAGS_1) together - a real toolchain always emits
	 * both under `-z now`, confirmed against a real reference build:
	 * without DF_BIND_NOW specifically, ld.so silently skipped this
	 * whole object's own relocation processing entirely (every GOT
	 * slot stayed zero, first indirect call/read crashing) - force
	 * every relocation resolved BEFORE _start runs, the entire
	 * reason no lazy-binding PLT trampoline/resolver exists anywhere
	 * in this project's own code. */
	{
		unsigned char *dyn = blob + dynamicoff;
		int k = 0;
#define DYNTAG(tag, val) do { put64(dyn+16*k, (uint64_t)(tag)); put64(dyn+16*k+8, (uint64_t)(val)); k++; } while(0)
		for(i = 0; i < nneededlibs; i++)
			DYNTAG(1, neededliboff[i]);	/* DT_NEEDED, one per distinct library */
		if(outsoname != NULL)
			DYNTAG(14, sonameoff);		/* DT_SONAME */
		if(initarraysz > 0){
			DYNTAG(25, initarray);		/* DT_INIT_ARRAY */
			DYNTAG(27, initarraysz);	/* DT_INIT_ARRAYSZ */
		}
		if(finiarraysz > 0){
			DYNTAG(26, finiarray);		/* DT_FINI_ARRAY */
			DYNTAG(28, finiarraysz);	/* DT_FINI_ARRAYSZ */
		}
		DYNTAG(4, seg_data_base+dynblobbase+hashoff);	/* DT_HASH */
		DYNTAG(5, seg_data_base+dynblobbase+dynstroff);	/* DT_STRTAB */
		DYNTAG(6, seg_data_base+dynblobbase+dynsymoff);	/* DT_SYMTAB */
		DYNTAG(10, dynstrsize);			/* DT_STRSZ */
		DYNTAG(11, 24);				/* DT_SYMENT */
		DYNTAG(3, seg_data_base+dynblobbase+gotpltoff);	/* DT_PLTGOT */
		DYNTAG(2, relapltsize);			/* DT_PLTRELSZ */
		DYNTAG(20, 7 /* RELA */);		/* DT_PLTREL */
		DYNTAG(23, seg_data_base+dynblobbase+relapltoff);	/* DT_JMPREL */
		if(reladynsize > 0){
			DYNTAG(7, seg_data_base+dynblobbase+reladynoff);	/* DT_RELA */
			DYNTAG(8, reladynsize);			/* DT_RELASZ */
			DYNTAG(9, 24);				/* DT_RELAENT */
		}
		/* DT_FLAGS: DF_BIND_NOW (-shared: lazy); DF_STATIC_TLS when the
		 * object's own TLS is reached initial-exec */
		DYNTAG(30, (shared ? 0 : 0x8) | (ntls > 0 ? 0x10 : 0));
		/* DT_FLAGS_1: DF_1_NOW, plus DF_1_PIE for -pie */
		DYNTAG(0x6ffffffb, shared ? 0 : pie ? 0x08000001 : 1);
		if(runpath != NULL)
			DYNTAG(29, runpathoff);		/* DT_RUNPATH */
		DYNTAG(0, 0);				/* DT_NULL: mandatory terminator */
#undef DYNTAG
		(void)k;
	}

	*outbloblen = bloblen;
	*outdynoff = dynamicoff;
	return blob;
}

/*
 * Builds the Elf64Sym[] elf64writesyms()/elf64writedynsyms() append as
 * a real .symtab (objfmt/elf64.h's own note on why - a real native-
 * backend miscompilation this session hit was undebuggable without
 * one). Only globalsyms[] (this file's own merged, resolved symbol
 * table) CODE entries - a real function's own final, absolute address
 * is exactly `Globalsym.addr` already, no further translation needed;
 * DATA symbols are left out for now (elf64.c's own trailer only
 * declares a .text section for st_shndx to point at - a real answer
 * needs a .data section header too, not done this session). Sizes are
 * inferred by sorting the resulting list by address and taking the
 * gap to the next symbol (the last one's gap is to `codeend`, the
 * final `codelen` including the `_start` stub and every PLT stub
 * builddynblob()/buildstartstub() added) - Obj6Sym itself never
 * tracked a function's own size, only where it starts.
 */
static int
symaddrcmp(const void *a, const void *b)
{
	Globalsym *const *pa = a, *const *pb = b;
	int c;

	if((*pa)->addr < (*pb)->addr)
		return -1;
	if((*pa)->addr > (*pb)->addr)
		return 1;
	c = strcmp((*pa)->name, (*pb)->name);
	return c;
}

static int
buildelfsyms(Elf64Sym **out, long codeend)
{
	Globalsym **ptrs;
	Elf64Sym *syms;
	int i, n;

	ptrs = xmalloc((long)sizeof(Globalsym *) * nglobalsyms);
	n = 0;
	for(i = 0; i < nglobalsyms; i++)
		if(globalsyms[i].section == Obj6Code)
			ptrs[n++] = &globalsyms[i];
	qsort(ptrs, (size_t)n, sizeof(Globalsym *), symaddrcmp);

	syms = xmalloc((long)sizeof(Elf64Sym) * (n > 0 ? n : 1));
	for(i = 0; i < n; i++){
		long next;
		int j;

		/* Aliases share one address interval. Skip every equal-address
		 * symbol when finding its end so qsort tie order cannot create
		 * zero/negative pseudo-ranges; symaddrcmp picks a stable name order. */
		for(j = i + 1; j < n && ptrs[j]->addr == ptrs[i]->addr; j++)
			;
		next = j < n ? ptrs[j]->addr : codeend;
		/* Globalsym.addr and codeend must both be final virtual
		 * addresses.  Passing codelen here used to mix a code-relative
		 * size with an absolute st_value; the final function then
		 * underflowed into a huge unsigned st_size. */
		if(next < ptrs[i]->addr)
			fatal("invalid ELF symbol range for '%s': %#lx..%#lx",
				ptrs[i]->name, ptrs[i]->addr, next);
		syms[i].name = ptrs[i]->name;
		syms[i].value = (unsigned long)ptrs[i]->addr;
		syms[i].size = (unsigned long)(next - ptrs[i]->addr);
	}
	free(ptrs);
	*out = syms;
	return n;
}

static int
symoffcmp(const void *a, const void *b)
{
	Obj6Sym *const *pa = a, *const *pb = b;
	int c;

	if((*pa)->offset < (*pb)->offset)
		return -1;
	if((*pa)->offset > (*pb)->offset)
		return 1;
	c = strcmp((*pa)->name, (*pb)->name);
	return c;
}

static int
lineoffcmp(const void *a, const void *b)
{
	const Obj6Line *pa = a, *pb = b;

	if(pa->offset < pb->offset)
		return -1;
	if(pa->offset > pb->offset)
		return 1;
	return 0;
}

/*
 * Builds one DwarfCU (objfmt/dwarf.h) per input object file that carries
 * real line data (obj6.h's own Obj6Line - native.c's recordline()) -
 * one CU per real source file, matching how alefc -6 already compiles
 * one .c file at a time. Every address (function lowpc/highpc, each
 * line's own pc) is translated into its final, absolute form here -
 * codeaddr(f) + localoffset, codeaddr(f) the address of offset 0 of f's
 * code (an ELF image's `elf64base + hdrsz + codebase`, the sum
 * addglobalsym()/buildelfsyms() already use; a raw image's secaddr()) -
 * alef-ld is the only
 * place that ever knows a file's own final placement in the merged
 * image, so this is the only place a DwarfCU's own absolute PCs can
 * be built. A file's own Obj6Code Obj6Sym entries (every real function
 * this file defines, static or not - six_object()'s own note) give
 * each function's bounds the same way buildelfsyms() infers a
 * function's size: sorted by offset, each one's own end is the next
 * one's start (or codelen, for the last). Obj6Line entries are then
 * bucketed into whichever function's own range they fall in.
 */
#ifdef ALEF_FEATURE_DWARF
/* A function of a raw image's code (builddwarfcus, writedebug): a symbol
 * with a size (.size, the compiler's functions) or a global one - not a
 * label within a function */
static int
isfunc(const Obj6Sym *y)
{
	return y->section == Obj6Code && (y->size > 0 || y->global);
}

/* An ELF image's code address of an object (builddwarfcus): its header
 * size, set before the call */
static long elfhdrsz;

static long
elfcodeaddr(Objfile *f)
{
	return elf64base + elfhdrsz + f->codebase;
}

/* the object of each CU builddwarfcus made, by its index */
static int *dwarfcuobj;

static int
builddwarfcus(DwarfCU **out, long (*codeaddr)(Objfile*), int funcsonly)
{
	DwarfCU *cus;
	static char cwdbuf[4096];
	char *cwd;
	int i, ncu;

	cwd = getcwd(cwdbuf, sizeof cwdbuf);
	if(cwd == NULL)
		cwd = ".";

	cus = xmalloc((long)sizeof(DwarfCU) * (nobjfiles > 0 ? nobjfiles : 1));
	free(dwarfcuobj);
	dwarfcuobj = xmalloc((long)sizeof *dwarfcuobj * (nobjfiles > 0 ? nobjfiles : 1));
	ncu = 0;
	for(i = 0; i < nobjfiles; i++){
		Objfile *f = &objfiles[i];
		Obj6Sym **fsyms;
		Obj6Line *sortedlines;
		DwarfFunc *funcs;
		int nfsyms, nfuncs, j, k;

		if(f->nlines == 0 || f->filename == NULL || f->filename[0] == 0)
			continue;

		fsyms = xmalloc((long)sizeof(Obj6Sym *) * (f->nsyms > 0 ? f->nsyms : 1));
		nfsyms = 0;
		for(j = 0; j < f->nsyms; j++)
			if(f->syms[j].section == Obj6Code && (!funcsonly || isfunc(&f->syms[j])))
				fsyms[nfsyms++] = &f->syms[j];
		qsort(fsyms, (size_t)nfsyms, sizeof(Obj6Sym *), symoffcmp);

		if(nfsyms == 0){
			free(fsyms);
			continue;
		}

		sortedlines = xmalloc((long)sizeof(Obj6Line) * f->nlines);
		memcpy(sortedlines, f->lines, (long)sizeof(Obj6Line) * f->nlines);
		qsort(sortedlines, (size_t)f->nlines, sizeof(Obj6Line), lineoffcmp);

		funcs = xmalloc((long)sizeof(DwarfFunc) * nfsyms);
		nfuncs = 0;
		k = 0;
		for(j = 0; j < nfsyms; j++){
			long lo, hi;
			int next;
			DwarfLine *flines;
			int nflines, m, q;

			lo = fsyms[j]->offset;
			/* Emit one DIE/range for an address alias group. The stable
			 * offset/name sort makes the first (lexicographically smallest)
			 * name its canonical DWARF name. */
			for(next = j + 1; next < nfsyms && fsyms[next]->offset == lo; next++)
				;
		hi = next < nfsyms ? fsyms[next]->offset : f->codelen;
			if(funcsonly && fsyms[j]->size > 0 && lo + fsyms[j]->size < hi)
				hi = lo + fsyms[j]->size;
			if(hi < lo || hi > f->codelen)
				fatal("invalid DWARF function range in '%s': %ld..%ld",
					f->name, lo, hi);

			m = k;
			while(m < f->nlines && sortedlines[m].offset < hi)
				m++;
			nflines = m - k;

			flines = xmalloc((long)sizeof(DwarfLine) * (nflines > 0 ? nflines : 1));
			for(q = 0; q < nflines; q++){
				flines[q].pc = (unsigned long)(codeaddr(f) + sortedlines[k+q].offset);
				flines[q].line = sortedlines[k+q].srcline;
			}

			funcs[nfuncs].name = fsyms[j]->name;
			funcs[nfuncs].lowpc = (unsigned long)(codeaddr(f) + lo);
			funcs[nfuncs].highpc = (unsigned long)(codeaddr(f) + hi);
			funcs[nfuncs].lines = flines;
			funcs[nfuncs].nlines = nflines;
			nfuncs++;
			k = m;
			j = next - 1;
		}

		cus[ncu].filename = f->filename;
		cus[ncu].compdir = cwd;
		cus[ncu].funcs = funcs;
		cus[ncu].nfuncs = nfuncs;
		dwarfcuobj[ncu] = i;
		ncu++;

		free(fsyms);
		free(sortedlines);
	}

	*out = cus;
	return ncu;
}
#endif /* ALEF_FEATURE_DWARF */
#endif /* ALEF_FEATURE_ELF */

/*
 * Where an offset of a raw image's data blob - every input's .data,
 * then .rodata, .init_array, .fini_array, then .bss - is at run time:
 * contiguous from the data VMA, except under a script's LOAD
 * (memscript.h), where .rodata, .init_array and .fini_array stay in
 * the ROM after the code while .data and .bss go to RAM.
 */
static struct {
	int load;
	long data_vma, dataend, initlen, romdata;
	long text_base;
	const MemLayout *layout;
} bin;

static long
binaddr(long off)
{
	if(!bin.load || off < bin.dataend)
		return bin.data_vma + off;
	if(off < bin.initlen)
		return bin.romdata + off - bin.dataend;
	return bin.data_vma + bin.dataend + off - bin.initlen;
}

/* The address of offset 0 of a section of an object in a raw image: the
 * code and .rodata of an object of a SEGMENT are at its address, one
 * after the other (codebase and rodatabase are offsets in it) */
static long
secaddr(Objfile *f, int section)
{
	if(f->seg >= 0 && section == Obj6Code)
		return bin.layout->segs[f->seg].vma + f->codebase;
	if(f->seg >= 0 && section == Obj6Rodata)
		return bin.layout->segs[f->seg].vma + f->rodatabase;
	if(section == Obj6Code)
		return bin.text_base + f->codebase;
	return binaddr(objdatabase(f, section));
}

/*
 * --debug=file: beside a raw image, the ELF32 a debugger reads (fmt/
 * elf32.h) - the code at its addresses (the program's, then each
 * SEGMENT's), every object's symbols, the DWARF line tables, the -march
 * (.alef.march). The Z80 family only: the processor -march names is its
 * e_flags.
 */
static char *debugpath;
static char *marchname;

#if defined(ALEF_FEATURE_ELF) && defined(ALEF_FEATURE_DWARF)
static long
bincodeaddr(Objfile *f)
{
	return secaddr(f, Obj6Code);
}

static void
debugsec(Elf32Section *x, const char *name, unsigned long addr, const unsigned char *data,
	long size, int alloc)
{
	x->name = name;
	x->addr = addr;
	x->data = data;
	x->size = size;
	x->alloc = alloc;
}

static void
writedebug(char *path, unsigned char *code, long codelen, long text_base,
	MemLayout *layout, unsigned char **segbuf, long *seglen)
{
	static const struct { const char *march; unsigned long flags; } z80flags[] = {
		{"8080", Elf32Z80}, {"z80", Elf32Z80}, {"z180", Elf32Z180},
		{"r800", Elf32R800}, {"ez80", Elf32Ez80}, {"z280", Elf32Z80},
	};
	Elf32Section *secs;
	Elf32Symbol *syms;
	DwarfCU *cus;
	unsigned char *dinfo, *dabbrev, *dline, *dstr;
	char *segtext;
	long dinfosz, dabbrevsz, dlinesz, dstrsz;
	unsigned long flags;
	char (*segname)[16];
	int i, j, k, s, nsecs, nsyms, ncus;

	flags = 0;
	for(k = 0; k < (int)(sizeof z80flags / sizeof z80flags[0]); k++)
		if(marchname != NULL && strcmp(marchname, z80flags[k].march) == 0)
			flags = z80flags[k].flags;
	if(flags == 0)
		fatal("--debug: a Z80-family -march only (have '%s')",
			marchname != NULL ? marchname : "none");

	ncus = builddwarfcus(&cus, bincodeaddr, 1);
	dinfo = dabbrev = dline = dstr = NULL;
	dinfosz = dabbrevsz = dlinesz = dstrsz = 0;
	if(ncus > 0 && dwarf_build(cus, ncus, 4, &dinfo, &dinfosz, &dabbrev, &dabbrevsz,
	   &dline, &dlinesz, &dstr, &dstrsz) != 0)
		fatal("out of memory building DWARF line info");

	/* .text, a .seg<n> each, then the DWARF; the functions and the data
	 * as symbols, not the labels within the functions */
	secs = xmalloc((long)sizeof *secs * (layout->nsegs + 7));
	segname = xmalloc((long)sizeof *segname * (layout->nsegs > 0 ? layout->nsegs : 1));
	nsecs = 0;
	debugsec(&secs[nsecs++], ".text", (unsigned long)text_base, code, codelen, 1);
	for(s = 0; s < layout->nsegs; s++){
		snprintf(segname[s], sizeof segname[s], ".seg%d", s);
		debugsec(&secs[nsecs++], segname[s], (unsigned long)layout->segs[s].vma,
			segbuf[s], seglen[s], 1);
	}
	debugsec(&secs[nsecs++], ".debug_info", 0, dinfo, dinfosz, 0);
	debugsec(&secs[nsecs++], ".debug_abbrev", 0, dabbrev, dabbrevsz, 0);
	debugsec(&secs[nsecs++], ".debug_line", 0, dline, dlinesz, 0);
	debugsec(&secs[nsecs++], ".debug_str", 0, dstr, dstrsz, 0);
	/* the processor by its -march name: the 8080 and the z280 have the
	 * Z80's e_flags */
	debugsec(&secs[nsecs++], ".alef.march", 0, (const unsigned char *)marchname,
		(long)strlen(marchname), 0);
	/* where each piece of code lies in the image, for a debugger to tell
	 * which is mapped where several run at one address (the segments of
	 * a mapped ROM): "text VMA SIZE OFFSET" (OFFSET - when the image is
	 * not a ROM), "seg N VMA SIZE OFFSET", "cu INDEX N" for the DWARF
	 * units of a segment's objects */
	segtext = xmalloc(64L * (layout->nsegs + ncus + 2));
	k = 0;
	if(bin.load)
		k += sprintf(segtext + k, "text 0x%lx 0x%lx 0x%lx\n", (unsigned long)text_base,
			(unsigned long)codelen, (unsigned long)layout->load_at);
	else
		k += sprintf(segtext + k, "text 0x%lx 0x%lx -\n", (unsigned long)text_base,
			(unsigned long)codelen);
	for(s = 0; s < layout->nsegs; s++)
		k += sprintf(segtext + k, "seg %d 0x%lx 0x%lx 0x%lx\n", s,
			(unsigned long)layout->segs[s].vma, (unsigned long)seglen[s],
			(unsigned long)layout->segs[s].fileoff);
	for(i = 0; i < ncus; i++)
		if(objfiles[dwarfcuobj[i]].seg >= 0)
			k += sprintf(segtext + k, "cu %d %d\n", i, objfiles[dwarfcuobj[i]].seg);
	debugsec(&secs[nsecs++], ".alef.segs", 0, (const unsigned char *)segtext, k, 0);

	nsyms = 0;
	for(i = 0; i < nobjfiles; i++)
		nsyms += objfiles[i].nsyms;
	syms = xmalloc((long)sizeof *syms * (nsyms > 0 ? nsyms : 1));
	nsyms = 0;
	for(i = 0; i < nobjfiles; i++){
		Objfile *f = &objfiles[i];

		for(j = 0; j < f->nsyms; j++){
			Obj6Sym *y = &f->syms[j];
			int incode = y->section == Obj6Code;

			if(incode && !isfunc(y))
				continue;
			syms[nsyms].name = y->name;
			syms[nsyms].value = (unsigned long)(secaddr(f, y->section) + y->offset);
			syms[nsyms].size = (unsigned long)y->size;
			syms[nsyms].section = !incode ? -1 : f->seg >= 0 ? 1 + f->seg : 0;
			syms[nsyms].func = incode;
			syms[nsyms].global = y->global;
			nsyms++;
		}
	}
	if(elf32write(path, Elf32EmZ80, flags, (unsigned long)text_base, secs, nsecs, syms, nsyms) != 0)
		fatal("cannot write '%s': %s", path, strerror(errno));
	free(syms);
	free(segname);
	free(secs);
	dwarf_free(dinfo, dabbrev, dline, dstr);
	for(i = 0; i < ncus; i++){
		for(j = 0; j < cus[i].nfuncs; j++)
			free((void*)cus[i].funcs[j].lines);
		free((void*)cus[i].funcs);
	}
	free(cus);
}
#endif

/*
 * --format=bin: a raw, headerless binary image (no ELF). Default layout
 * is code then data back-to-back at `org` (CP/M .COM uses 0x100). With
 * --script=, MEMORY regions place .text and .data/.bss independently
 * (ROM vs RAM) — ISA-agnostic; see alef-ld/memscript.c and machines/.
 *
 * Deliberately NOT built on top of resolvesym()/the rest of main()'s
 * own ELF-specific machinery. Unresolved symbols are fatal().
 */
static void
linkbin(char *outpath, char *mappath, MemLayout *layout)
{
	unsigned char *code, *data, *image;
	long codelen, datalen, bsslen, initlen;
	long text_base, data_vma, file_data_off, imagesz;
	long dataend;
	int i, j, fd;
	int s;
	long seglen[sizeof layout->segs / sizeof layout->segs[0]];
	unsigned char *segbuf[sizeof layout->segs / sizeof layout->segs[0]];

	text_base = layout->text_base;
	bin.text_base = text_base;
	bin.layout = layout;
	codelen = 0;
	datalen = 0;
	bsslen = 0;
	for(i = 0; i < nobjfiles; i++)
		if(objfiles[i].tdatalen || objfiles[i].tbsslen)
			fatal("'%s': thread-local variables need an ELF output (PT_TLS)",
				objfiles[i].name);

	/* SEGMENT: the objects named there (by their last path component) */
	for(i = 0; i < nobjfiles; i++)
		objfiles[i].seg = -1;
	for(s = 0; s < layout->nsegs; s++){
		char names[sizeof layout->segs[0].objs], *tok;

		strcpy(names, layout->segs[s].objs);
		for(tok = strtok(names, " \t"); tok != NULL; tok = strtok(NULL, " \t")){
			for(i = 0; i < nobjfiles; i++){
				const char *base = strrchr(objfiles[i].name, '/');

				base = base ? base + 1 : objfiles[i].name;
				if(strcmp(base, tok) == 0)
					break;
			}
			if(i == nobjfiles)
				fatal("memory script: SEGMENT at 0x%lx names '%s', which is not linked",
					(unsigned long)layout->segs[s].fileoff, tok);
			if(objfiles[i].seg >= 0)
				fatal("memory script: '%s' is in two SEGMENT", tok);
			objfiles[i].seg = s;
		}
	}
	/* each segment: the code of its objects, then their .rodata */
	for(s = 0; s < layout->nsegs; s++){
		seglen[s] = 0;
		for(i = 0; i < nobjfiles; i++)
			if(objfiles[i].seg == s){
				objfiles[i].codebase = seglen[s];
				seglen[s] += objfiles[i].codelen;
			}
		for(i = 0; i < nobjfiles; i++)
			if(objfiles[i].seg == s){
				objfiles[i].rodatabase = seglen[s];
				seglen[s] += objfiles[i].rodatalen;
			}
		if(seglen[s] > layout->segs[s].size)
			fatal("segment at 0x%lx (address 0x%lx) does not fit: %ld bytes, past %ld",
				(unsigned long)layout->segs[s].fileoff, (unsigned long)layout->segs[s].vma,
				seglen[s], layout->segs[s].size);
		segbuf[s] = xmalloc(seglen[s] ? seglen[s] : 1);
	}

	for(i = 0; i < nobjfiles; i++){
		if(objfiles[i].seg < 0){
			objfiles[i].codebase = codelen;
			codelen += objfiles[i].codelen;
		}
		datalen = (datalen + binalign - 1) & ~(binalign - 1);
		objfiles[i].database = datalen;
		datalen += objfiles[i].datalen;
	}
	dataend = datalen;	/* .data ends; .rodata, init, fini follow */
	for(i = 0; i < nobjfiles; i++){
		if(objfiles[i].seg >= 0)
			continue;
		datalen = (datalen + binalign - 1) & ~(binalign - 1);
		objfiles[i].rodatabase = datalen;
		datalen += objfiles[i].rodatalen;
	}
	datalen = (datalen + binalign - 1) & ~(binalign - 1);
	for(i = 0; i < nobjfiles; i++){
		objfiles[i].initbase = datalen;
		datalen += objfiles[i].initlen;
	}
	for(i = 0; i < nobjfiles; i++){
		objfiles[i].finibase = datalen;
		datalen += objfiles[i].finilen;
	}
	initlen = datalen;	/* initialized image size before bss */
	for(i = 0; i < nobjfiles; i++){
		/* Raw images: no ELF page align — keep bss tight, only the
		 * alignment the object itself asked for (.align in .bss). */
		if(objfiles[i].bsslen != 0 && objfiles[i].align[Obj6Bss] > 1) {
			long a = objfiles[i].align[Obj6Bss];	/* a power of two */

			/* objalign() is ELF-only (elfobj.h); a raw image may have no ELF */
			bsslen = ((datalen + bsslen + a - 1) & ~(a - 1)) - datalen;
		}
		objfiles[i].bssbase = datalen + bsslen;
		bsslen += objfiles[i].bsslen;
	}
	datalen += bsslen;

	if(layout->have_data_region)
		data_vma = layout->data_base;
	else
		data_vma = text_base + codelen;
	bin.load = layout->load_in_text;
	bin.data_vma = data_vma;
	bin.dataend = dataend;
	bin.initlen = initlen;
	bin.romdata = text_base + codelen;
	if(bin.load && layout->text_limit &&
	   text_base + codelen + initlen > layout->text_limit)
		fatal("ROM does not fit: code %ld, rodata %ld, .data image %ld - ends at 0x%lx, past 0x%lx",
			codelen, initlen - dataend, dataend,
			(unsigned long)(text_base + codelen + initlen), (unsigned long)layout->text_limit);

	/* the data region may lie below the code or above it (with LOAD,
	 * the code's region also holds the .data image) */
	if(layout->have_data_region && data_vma < text_base + codelen + (bin.load ? initlen : 0) &&
	   data_vma + datalen > text_base)
		fatal("memory script: data region (0x%lx) overlaps text (0x%lx..0x%lx)",
			(unsigned long)data_vma, (unsigned long)text_base,
			(unsigned long)(text_base + codelen + (bin.load ? initlen : 0)));
	/* without LOAD the image runs from the code up to the data */
	if(layout->have_data_region && !bin.load && data_vma < text_base)
		fatal("memory script: data region (0x%lx) below the code (0x%lx) needs LOAD",
			(unsigned long)data_vma, (unsigned long)text_base);
	if(layout->text_limit && text_base + codelen > layout->text_limit)
		fatal("code does not fit: ends at 0x%lx, past 0x%lx (%ld bytes too many)",
			(unsigned long)(text_base + codelen), (unsigned long)layout->text_limit,
			text_base + codelen - layout->text_limit);
	/* one region: code, data and bss share it */
	if(!layout->have_data_region && layout->text_limit &&
	   data_vma + datalen > layout->text_limit)
		fatal("image does not fit: ends at 0x%lx, past 0x%lx (%ld bytes too many: "
			"code %ld, data+bss %ld)",
			(unsigned long)(data_vma + datalen), (unsigned long)layout->text_limit,
			data_vma + datalen - layout->text_limit, codelen, datalen);
	if(layout->have_data_region && layout->data_limit &&
	   binaddr(datalen) > layout->data_limit)
		fatal("memory script: .data/.bss exceeds region (need %ld, limit ends 0x%lx)",
			binaddr(datalen) - data_vma, (unsigned long)layout->data_limit);

	code = xmalloc(codelen ? codelen : 1);
	memset(code, 0, (size_t)codelen);
	data = xmalloc(datalen ? datalen : 1);
	memset(data, 0, (size_t)datalen);
	for(i = 0; i < nobjfiles; i++){
		unsigned char *cbuf = objfiles[i].seg >= 0 ? segbuf[objfiles[i].seg] : code;
		unsigned char *rbuf = objfiles[i].seg >= 0 ? segbuf[objfiles[i].seg] : data;

		memcpy(cbuf + objfiles[i].codebase, objfiles[i].code, (size_t)objfiles[i].codelen);
		memcpy(data + objfiles[i].database, objfiles[i].data, (size_t)objfiles[i].datalen);
		if(objfiles[i].rodatalen)
			memcpy(rbuf + objfiles[i].rodatabase, objfiles[i].rodata,
				(size_t)objfiles[i].rodatalen);
		memcpy(data + objfiles[i].initbase, objfiles[i].init, (size_t)objfiles[i].initlen);
		memcpy(data + objfiles[i].finibase, objfiles[i].fini, (size_t)objfiles[i].finilen);
	}

	for(i = 0; i < nobjfiles; i++)
		for(j = 0; j < objfiles[i].nsyms; j++)
			if(objfiles[i].syms[j].global)
				addglobalsym(objfiles[i].syms[j].name,
					objfiles[i].syms[j].section,
					secaddr(&objfiles[i], objfiles[i].syms[j].section)
					+ objfiles[i].syms[j].offset,
					objfiles[i].syms[j].weak,
					objfiles[i].name);

	if(layout->stack)
		addglobalsym("__stack", Obj6Code, layout->stack, 0, "<script>");
	for(i = 0; i < ndefsyms; i++){
		char name[Obj6NameMax], *eq, *end;
		long v;

		eq = strchr(defsyms[i], '=');
		if(eq == NULL || eq == defsyms[i] || eq - defsyms[i] >= Obj6NameMax)
			fatal("--defsym '%s': expected name=value", defsyms[i]);
		memcpy(name, defsyms[i], (size_t)(eq - defsyms[i]));
		name[eq - defsyms[i]] = 0;
		v = strtol(eq + 1, &end, 0);
		if(eq[1] == 0 || *end != 0)
			fatal("--defsym '%s': the value is not a number", defsyms[i]);
		addglobalsym(name, Obj6Code, v, 0, "<--defsym>");
	}
	/* the first byte past .data/.bss: where a runtime heap can start */
	addglobalsym("__end", Obj6Data, binaddr(datalen), 1, "<linker>");
	if(bin.load) {
		/* for the startup code: copy .data from ROM, clear .bss */
		addglobalsym("__data_load_start", Obj6Code, text_base + codelen + initlen - dataend, 0, "<linker>");
		addglobalsym("__data_start", Obj6Data, data_vma, 0, "<linker>");
		addglobalsym("__data_end", Obj6Data, data_vma + dataend, 0, "<linker>");
		addglobalsym("__bss_start", Obj6Data, data_vma + dataend, 0, "<linker>");
		addglobalsym("__bss_end", Obj6Data, binaddr(datalen), 0, "<linker>");
		/* the first byte past the ROM image */
		addglobalsym("__load_end", Obj6Code, text_base + codelen + initlen, 0, "<linker>");
	} else
		/* the first byte past the image (code, then .data and
		 * .rodata) */
		addglobalsym("__load_end", Obj6Data, binaddr(initlen), 1, "<linker>");

	/* -m mapfile: each input's share of the image, then its symbols */
	if(mappath != NULL){
		FILE *mf;

		mf = fopen(mappath, "w");
		if(mf == NULL)
			fatal("'%s': %s", mappath, strerror(errno));
		for(i = 0; i < nobjfiles; i++)
			fprintf(mf, "%6ld code %6ld data %6ld rodata %6ld bss  %s\n",
				objfiles[i].codelen, objfiles[i].datalen,
				objfiles[i].rodatalen, objfiles[i].bsslen, objfiles[i].name);
		for(i = 0; i < nobjfiles; i++)
			for(j = 0; j < objfiles[i].nsyms; j++)
				fprintf(mf, "%016lx %s %s %s (%s)\n",
					secaddr(&objfiles[i], objfiles[i].syms[j].section)
					+ objfiles[i].syms[j].offset,
					objfiles[i].syms[j].section == Obj6Code ? "code" :
						(objfiles[i].syms[j].section == Obj6Bss ? "bss" :
						 (objfiles[i].syms[j].section == Obj6Rodata ? "rodata" : "data")),
					objfiles[i].syms[j].global ? "global" : "local",
					objfiles[i].syms[j].name, objfiles[i].name);
		if(fclose(mf) != 0)
			fatal("'%s': %s", mappath, strerror(errno));
	}

	/* every undefined symbol in one run, each with the first object that
	 * uses it, instead of stopping at the first */
	{
		char **seen = NULL;
		int nseen = 0, k;

		for(i = 0; i < nobjfiles; i++){
			Objfile *f = &objfiles[i];

			for(j = 0; j < f->nrelocs; j++){
				char *name = f->relocs[j].name;

				if(findsymlocal(f, name) != NULL || findglobalsym(name) != NULL)
					continue;
				for(k = 0; k < nseen && strcmp(seen[k], name) != 0; k++)
					;
				if(k < nseen)
					continue;
				seen = realloc(seen, (size_t)(nseen + 1) * sizeof seen[0]);
				if(seen == NULL)
					fatal("out of memory");
				seen[nseen++] = name;
				fprintf(stderr, "%s: undefined symbol '%s', referenced in '%s'\n",
					argv0, name, f->name);
			}
		}
		if(nseen > 0)
			exit(1);
		free(seen);
	}

	for(i = 0; i < nobjfiles; i++){
		Objfile *f = &objfiles[i];

		for(j = 0; j < f->nrelocs; j++){
			long addr = 0, flataddr;
			unsigned char *slot;
			Globalsym *g;
			Obj6Sym *own;

			/* this object's own definition first (a static is not the
			 * global of the same name in another file), a weak one
			 * yielding to whichever definition won the global table -
			 * as resolvesym() */
			own = findsymlocal(f, f->relocs[j].name);
			g = findglobalsym(f->relocs[j].name);
			if(own != NULL && !(own->weak && g != NULL))
				addr = secaddr(f, own->section) + own->offset;
			else if(g != NULL)
				addr = g->addr;
			else
				fatal("undefined symbol '%s', referenced in '%s'",
					f->relocs[j].name, f->name);
			addr += f->relocs[j].addend;

			if(f->seg >= 0 && (f->relocs[j].section == Obj6Code || f->relocs[j].section == Obj6Rodata)){
				slot = segbuf[f->seg] + (f->relocs[j].section == Obj6Code ? f->codebase : f->rodatabase)
					+ f->relocs[j].offset;
				flataddr = secaddr(f, f->relocs[j].section) + f->relocs[j].offset;
			}else if(f->relocs[j].section == Obj6Code){
				slot = code + f->codebase + f->relocs[j].offset;
				flataddr = text_base + f->codebase + f->relocs[j].offset;
			}else{
				long sectionbase = objdatabase(f, f->relocs[j].section);
				slot = data + sectionbase + f->relocs[j].offset;
				flataddr = binaddr(sectionbase) + f->relocs[j].offset;
			}
			switch(f->relocs[j].type){
			case RelAbs16:
				slot[0] = (unsigned char)addr;
				slot[1] = (unsigned char)(addr >> 8);
				break;
			case RelAbsLo8:
				slot[0] = (unsigned char)addr;
				break;
			case RelAbsHi8:
				slot[0] = (unsigned char)(addr >> 8);
				break;
			case RelAbs32:
				put32(slot, (uint32_t)addr);
				break;
			case RelAbs64:
				put64(slot, (uint64_t)addr);
				break;
			case RelPC32:
				put32(slot, (uint32_t)(addr - (flataddr + 4)));
				break;
			case RelPCRel32:
			case RelGotPCRel32:
			case RelPlt32:
				patchpcrel(slot, f->relocs[j].type, addr, flataddr, 0,
					f, f->relocs[j].name);
				break;
			case RelRiscvHi20:
				checkriscv(f, &f->relocs[j], addr);
				riscv_patch_hi20(slot, (uint64_t)addr);
				break;
			case RelRiscvLo12I:
				riscv_patch_lo12i(slot, (uint64_t)addr);
				break;
			case RelRiscvJal:
				checkriscv(f, &f->relocs[j], addr - flataddr);
				riscv_patch_jal(slot, (int32_t)(addr - flataddr));
				break;
			case RelRiscvBranch:
				checkriscv(f, &f->relocs[j], addr - flataddr);
				riscv_patch_branch(slot, (int32_t)(addr - flataddr));
				break;
			case RelRiscvPcrelHi20:
				checkriscv(f, &f->relocs[j], addr - flataddr);
				riscv_patch_hi20(slot, (uint64_t)(addr - flataddr));
				break;
			case RelRiscvPcrelLo12I:
				riscv_patch_lo12i(slot, (uint64_t)(addr - flataddr));
				break;
			default:
				fatal("internal: unknown reloc type %d", f->relocs[j].type);
			}
		}
	}

	if(debugpath != NULL){
#if defined(ALEF_FEATURE_ELF) && defined(ALEF_FEATURE_DWARF)
		writedebug(debugpath, code, codelen, text_base, layout, segbuf, seglen);
#else
		fatal("--debug requires ELF and DWARF support (not in this alef-ld build)");
#endif
	}

	/*
	 * Contiguous: code|data(+bss zeros) as before.
	 * Split ROM/RAM: pad to data VMA, write initialized data only
	 * (bss lives in RAM at runtime; not stored in the ROM image).
	 */
	if(bin.load){
		/* the ROM alone: code, .rodata/init/fini, the .data image */
		imagesz = codelen + initlen;
		if(layout->fill >= 0)
			imagesz = layout->text_limit - text_base;
		if(layout->image_size)
			imagesz = layout->image_size;
		image = xmalloc(imagesz ? imagesz : 1);
		if(layout->fill >= 0)
			memset(image, layout->fill, (size_t)imagesz);
		if(codelen)
			memcpy(image + layout->load_at, code, (size_t)codelen);
		if(initlen > dataend)
			memcpy(image + layout->load_at + codelen, data + dataend, (size_t)(initlen - dataend));
		if(dataend)
			memcpy(image + layout->load_at + codelen + initlen - dataend, data, (size_t)dataend);
		/* the segments and the raw files, each at its offset; no two
		 * of them, nor the first region's content, share a byte */
		{
			long off[1 + 2 * (sizeof layout->segs / sizeof layout->segs[0])];
			long len[sizeof off / sizeof off[0]];
			const char *what[sizeof off / sizeof off[0]];
			int n = 0, a, b;

			off[n] = layout->load_at;
			len[n] = codelen + initlen;
			what[n++] = "the program";
			for(s = 0; s < layout->nsegs; s++){
				if(layout->segs[s].fileoff + seglen[s] > imagesz)
					fatal("segment at 0x%lx is past the image (%ld bytes)",
						(unsigned long)layout->segs[s].fileoff, imagesz);
				memcpy(image + layout->segs[s].fileoff, segbuf[s], (size_t)seglen[s]);
				off[n] = layout->segs[s].fileoff;
				len[n] = seglen[s];
				what[n++] = layout->segs[s].objs;
			}
			for(s = 0; s < layout->nraws; s++){
				FILE *rf = fopen(layout->raws[s].path, "rb");
				long rl = 0;

				if(rf == NULL || fseek(rf, 0, SEEK_END) != 0 || (rl = ftell(rf)) < 0 ||
				   fseek(rf, 0, SEEK_SET) != 0)
					fatal("RAW '%s': %s", layout->raws[s].path, strerror(errno));
				if(layout->raws[s].fileoff + rl > imagesz)
					fatal("RAW '%s' at 0x%lx is past the image (%ld bytes)",
						layout->raws[s].path, (unsigned long)layout->raws[s].fileoff, imagesz);
				if(rl && fread(image + layout->raws[s].fileoff, 1, (size_t)rl, rf) != (size_t)rl)
					fatal("RAW '%s': cannot read", layout->raws[s].path);
				fclose(rf);
				off[n] = layout->raws[s].fileoff;
				len[n] = rl;
				what[n++] = layout->raws[s].path;
			}
			for(a = 0; a < n; a++)
				for(b = a + 1; b < n; b++)
					if(len[a] && len[b] && off[a] < off[b] + len[b] && off[b] < off[a] + len[a])
						fatal("image: '%s' (0x%lx..0x%lx) overlaps '%s' (0x%lx..0x%lx)",
							what[a], (unsigned long)off[a], (unsigned long)(off[a] + len[a] - 1),
							what[b], (unsigned long)off[b], (unsigned long)(off[b] + len[b] - 1));
		}
		fd = open(outpath, O_WRONLY|O_CREAT|O_TRUNC, 0644);
		if(fd < 0)
			fatal("cannot create '%s': %s", outpath, strerror(errno));
		if(imagesz > 0 && write(fd, image, (size_t)imagesz) != imagesz)
			fatal("write '%s': %s", outpath, strerror(errno));
		if(close(fd) != 0)
			fatal("write '%s': %s", outpath, strerror(errno));
		free(image);
	}else if(layout->have_data_region){
		file_data_off = data_vma - text_base;
		imagesz = file_data_off + initlen;
		image = xmalloc(imagesz ? imagesz : 1);
		memset(image, 0, (size_t)imagesz);
		if(codelen)
			memcpy(image, code, (size_t)codelen);
		if(initlen)
			memcpy(image + file_data_off, data, (size_t)initlen);
		fd = open(outpath, O_WRONLY|O_CREAT|O_TRUNC, 0644);
		if(fd < 0)
			fatal("cannot create '%s': %s", outpath, strerror(errno));
		if(imagesz > 0 && write(fd, image, (size_t)imagesz) != imagesz)
			fatal("write '%s': %s", outpath, strerror(errno));
		if(close(fd) != 0)
			fatal("write '%s': %s", outpath, strerror(errno));
		free(image);
	}else{
		fd = open(outpath, O_WRONLY|O_CREAT|O_TRUNC, 0644);
		if(fd < 0)
			fatal("cannot create '%s': %s", outpath, strerror(errno));
		if(codelen > 0 && write(fd, code, (size_t)codelen) != codelen)
			fatal("write '%s': %s", outpath, strerror(errno));
		if(datalen > 0 && write(fd, data, (size_t)datalen) != datalen)
			fatal("write '%s': %s", outpath, strerror(errno));
		if(close(fd) != 0)
			fatal("write '%s': %s", outpath, strerror(errno));
	}
	for(s = 0; s < layout->nsegs; s++)
		free(segbuf[s]);
	free(code);
	free(data);
}

/* The image being linked: what the command line asked for, then its parts. */
typedef struct Image Image;
struct Image {
	char *outpath, *mappath, *scriptpath, *entryname;
	int rawformat;		/* --format=bin */
	long orgaddr, limitaddr;
	int machine;
	int dynamic, stripsyms;
	int autorunpath;	/* runpath is -extralib's, not the user's */

	unsigned char *code, *data, *rodata;
	long codelen, datalen, bsslen, rodatalen;
	long hdrsz;		/* the headers, before the code */
	long initstart, initend, finistart, finiend;	/* in data */
	long dynoff;		/* .dynamic, in data */
	long plt0off, startstuboff;	/* in code */
	long krelative;		/* R_X86_64_RELATIVE entries filled */
};

/* Dynamic linking and position independence: 1 when argv[*ip] is one. */
static int
elfoption(Image *im, int argc, char **argv, int *ip)
{
	char *arg = argv[*ip];

	if(strcmp(arg, "-d") == 0){
#ifdef ALEF_FEATURE_ELF
		im->dynamic = 1;
#else
		(void)im;
		fatal("-d requires ELF support (not in this alef-ld build)");
#endif
	}else if(strcmp(arg, "-shared") == 0){
#ifdef ALEF_FEATURE_ELF
		shared = 1;
#else
		fatal("-shared requires ELF support (not in this alef-ld build)");
#endif
	}else if(strcmp(arg, "-E") == 0 || strcmp(arg, "--export-dynamic") == 0){
		exportdynamic = 1;
	}else if(strcmp(arg, "-needed-runpath") == 0){
		if(++*ip >= argc)
			usage();
		neededrunpath = argv[*ip];
	}else if(strcmp(arg, "-version-script") == 0){
		if(++*ip >= argc)
			usage();
		versionscript = argv[*ip];
	}else if(strcmp(arg, "-soname") == 0){
		if(++*ip >= argc)
			usage();
		outsoname = argv[*ip];
	}else if(strcmp(arg, "-pie") == 0){
#ifdef ALEF_FEATURE_ELF
		pie = 1;
#else
		fatal("-pie requires ELF support (not in this alef-ld build)");
#endif
	}else if(strcmp(arg, "-extralib") == 0){
		char *slash;

#ifdef ALEF_FEATURE_ELF
		if(++*ip >= argc)
			usage();
		if(nextralibs >= Maxextralibs)
			fatal("too many -extralib arguments (max %d)", Maxextralibs);
		extralibpath[nextralibs] = argv[*ip];
		slash = strrchr(extralibpath[nextralibs], '/');
		extralibsoname[nextralibs] = slash ? slash+1 : extralibpath[nextralibs];
		nextralibs++;
		/* Co-install: .so next to the executable (e.g. libalefrt.so
		 * in BINDIR). Explicit `-runpath` wins if already set. */
		if(runpath == NULL){
			runpath = "$ORIGIN";
			im->autorunpath = 1;
		}
#else
		(void)slash;
		fatal("-extralib requires ELF support (not in this alef-ld build)");
#endif
	}else if(strcmp(arg, "-runpath") == 0){
#ifdef ALEF_FEATURE_ELF
		if(++*ip >= argc)
			usage();
		runpath = argv[*ip];
#else
		fatal("-runpath requires ELF support (not in this alef-ld build)");
#endif
	}else
		return 0;
	return 1;
}

/* The image's format, layout and machine: 1 when argv[*ip] is one. */
static int
imageoption(Image *im, int argc, char **argv, int *ip)
{
	char *arg = argv[*ip];

	if(strncmp(arg, "-march=", 7) == 0){
		char *name = arg + 7;
		const IsaTarget *target = target_load(name);

		if(target == NULL)
			fatal("unknown -march '%s'", name);
		im->machine = target->info->elfmachine;
		marchname = name;
	}else if(strcmp(arg, "--format=bin") == 0){
		im->rawformat = 1;
	}else if(strncmp(arg, "--debug=", 8) == 0){
		debugpath = arg + 8;
		if(debugpath[0] == 0)
			fatal("empty --debug= path");
	}else if(strncmp(arg, "--defsym", 8) == 0 &&
	         (arg[8] == '=' || arg[8] == 0)){
		if(arg[8] == 0 && ++*ip >= argc)
			usage();
		if(ndefsyms >= Maxdefsyms)
			fatal("more than %d --defsym", Maxdefsyms);
		defsyms[ndefsyms++] = argv[*ip][0] == '-' ? argv[*ip] + 9 : argv[*ip];
	}else if(strncmp(arg, "--org=", 6) == 0){
		char *end;

		im->orgaddr = strtol(arg + 6, &end, 0);
		if(*end != 0)
			fatal("malformed --org value '%s' (expected a real integer, e.g. 0x100)", arg + 6);
	}else if(strncmp(arg, "--limit=", 8) == 0){
		char *end;

		im->limitaddr = strtol(arg + 8, &end, 0);
		if(*end != 0 || im->limitaddr <= 0)
			fatal("malformed --limit value '%s' (expected an address, e.g. 0xF000)", arg + 8);
	}else if(strncmp(arg, "--script=", 9) == 0){
		im->scriptpath = arg + 9;
		if(im->scriptpath[0] == 0)
			fatal("empty --script= path");
	}else if(strcmp(arg, "-T") == 0){
		if(++*ip >= argc)
			usage();
		im->scriptpath = argv[*ip];
	}else
		return 0;
	return 1;
}

static void
option(Image *im, int argc, char **argv, int *ip)
{
	char *arg = argv[*ip];

	if(elfoption(im, argc, argv, ip) || imageoption(im, argc, argv, ip))
		return;
	if(strcmp(arg, "-o") == 0){
		if(++*ip >= argc)
			usage();
		im->outpath = argv[*ip];
	}else if(strcmp(arg, "-m") == 0){
		if(++*ip >= argc)
			usage();
		im->mappath = argv[*ip];
	}else if(strcmp(arg, "-e") == 0){
		/* static images only: start at this symbol instead of main
		 * (a Unix crt's _start, which then calls main itself) */
		if(++*ip >= argc)
			usage();
		im->entryname = argv[*ip];
	}else if(strcmp(arg, "-s") == 0){
		/* Strip static symbols: buildelfsyms() (below) is simply
		 * never called, same "withhold the data instead of
		 * generating it and discarding it later" protocol -g0
		 * already established for DWARF (globl.h's own
		 * `debuginfo` note) - elf64.c's own buildtrailer() already
		 * treats `nsyms == 0` as "no .symtab/.strtab section at
		 * all", not just an empty one. `.dynsym`/`.dynstr`
		 * (builddynblob(), untouched by this flag) are a
		 * completely separate table the dynamic linker itself
		 * needs at load time - real `strip`'s own well-known rule,
		 * kept here too. */
		im->stripsyms = 1;
	}else if(arg[0] == '-' && arg[1] != 0){
		/*
		 * Every other flag lua/makefile's own real `cc`-shaped
		 * link line already passes (`-Wl,-E`, real linker-driver-
		 * only flags with no meaning for THIS linker at all: this
		 * linker never exports symbols of its own for anything
		 * else to dynamically bind against - elf64.h's own
		 * header) and any real library name (`-lm`, `-ldl` -
		 * likewise: `-d` (above) is the one real opt-in that
		 * matters, "resolve whatever's left against the real
		 * system libc.so.6 at load time" - which library
		 * specifically was never this linker's own decision to
		 * make either way) - accepted and silently ignored, same
		 * "don't error on a flag that doesn't apply, don't guess
		 * at implementing it speculatively either" choice this
		 * project already makes elsewhere (indsp's own Tcqual
		 * note, sclass's own port note).
		 */
	}else{
		addinput(arg);
	}
}

/* --format=bin: the image is the memory it fills. */
static void
rawimage(Image *im)
{
#ifdef ALEF_FEATURE_RAWBIN
	MemLayout memlayout;
	char scripterrmsg[256];

	if(im->scriptpath){
		if(memscript_load(im->scriptpath, &memlayout, scripterrmsg, sizeof scripterrmsg) != 0)
			fatal("--script=%s: %s", im->scriptpath, scripterrmsg);
	}else
		memscript_flat(&memlayout, im->orgaddr);
	if(im->limitaddr)
		memlayout.text_limit = im->limitaddr;
#ifdef ALEF_FEATURE_ELF
	binalign = im->machine == Elf64MachineX86_64 || im->machine == Elf64MachineRiscv ? 8 : 1;
#endif
	linkbin(im->outpath, im->mappath, &memlayout);
#else
	(void)im;
	fatal("--format=bin requires RAWBIN support (not in this alef-ld build)");
#endif
}

#ifdef ALEF_FEATURE_ELF

/* What -shared and -pie mean for the rest. */
static void
setmodes(Image *im)
{
	if(shared){
		/* the -pie relocation rules, with exports and no start code */
		im->dynamic = 1;
		pie = 1;
		if(im->autorunpath)
			runpath = NULL;	/* only an explicit -runpath */
	}
	if(pie && im->rawformat)
		fatal("%s needs an ELF output", shared ? "-shared" : "-pie");
	elf64pie = pie;
	if(pie){
		/* position-independent: linked at 0, segments back to back */
		elf64base = 0;
		elf64rodatabase = 0;
		elf64database = 0;
	}
	seg_rodata_base = elf64rodatabase;
	seg_data_base = elf64database;
	elf64lazy = shared;
}

/* Each object's place in the code, data and read-only data. */
static void
layoutsections(Image *im)
{
	int i;

	im->codelen = 0;
	im->datalen = 0;
	im->bsslen = 0;
	im->rodatalen = 0;
	/*
	 * Each object's data and read-only data start on a 16-byte boundary:
	 * an object lays its own variables out aligned from offset 0, and an
	 * odd-sized neighbour (a `char name[] = "…"`) must not shift them - a
	 * pthread mutex or a futex word off its natural alignment makes the
	 * kernel refuse it, an SSE load of a misaligned constant faults.
	 * Pointer arrays (init/fini) likewise start 8-aligned.
	 */
	for(i = 0; i < nobjfiles; i++){
		objfiles[i].codebase = im->codelen;
		im->datalen = objalign(im->datalen, objfiles[i].align[Obj6Data] > 16 ? objfiles[i].align[Obj6Data] : 16);
		im->rodatalen = objalign(im->rodatalen, objfiles[i].align[Obj6Rodata] > 16 ? objfiles[i].align[Obj6Rodata] : 16);
		objfiles[i].database = im->datalen;
		objfiles[i].rodatabase = im->rodatalen;
		im->codelen += objfiles[i].codelen;
		im->datalen += objfiles[i].datalen;
		im->rodatalen += objfiles[i].rodatalen;
	}
	im->datalen = (im->datalen + 7) & ~7L;
	im->initstart = im->datalen;
	for(i = 0; i < nobjfiles; i++){
		objfiles[i].initbase = im->datalen;
		im->datalen += objfiles[i].initlen;
	}
	im->initend = im->datalen;
	im->finistart = im->datalen;
	for(i = 0; i < nobjfiles; i++){
		objfiles[i].finibase = im->datalen;
		im->datalen += objfiles[i].finilen;
	}
	im->finiend = im->datalen;
}

/*
 * Thread-local storage: every file's .tdata, then every .tbss, form
 * one TLS initialization image (PT_TLS) at `tlsimage` in data[] -
 * the template each thread's block is copied from. Only .tdata is
 * file-backed; .tbss is PT_TLS p_memsz alone. A TLS symbol's address
 * is its place in the template, and RelTpoff32 turns that into the
 * x86-64 local-exec offset from the thread pointer: the executable's
 * block ends at %fs:0 (TLS variant II), and both glibc's ld.so and
 * musl put it at -roundup(memsz, align).
 */
static void
layouttls(Image *im)
{
	long tfile, tbss;
	int i;

	tfile = tbss = 0;
	for(i = 0; i < nobjfiles; i++){
		if(objfiles[i].tdatalen == 0)
			continue;
		tfile = (tfile + Tlsfilealign - 1) & ~(Tlsfilealign - 1L);
		objfiles[i].tdatabase = tfile;
		tfile += objfiles[i].tdatalen;
	}
	tlsbssoff = (tfile + Tlsfilealign - 1) & ~(Tlsfilealign - 1L);
	for(i = 0; i < nobjfiles; i++){
		if(objfiles[i].tbsslen == 0)
			continue;
		tbss = (tbss + Tlsfilealign - 1) & ~(Tlsfilealign - 1L);
		objfiles[i].tbssbase = tlsbssoff + tbss;
		tbss += objfiles[i].tbsslen;
	}
	if(tfile > 0 || tbss > 0){
		tlsimage = (im->datalen + Tlsalign - 1) & ~(Tlsalign - 1L);
		for(i = 0; i < nobjfiles; i++){
			objfiles[i].tdatabase += tlsimage;
			objfiles[i].tbssbase += tlsimage;
		}
		im->datalen = tlsimage + tfile;
		tlsmemsz = tlsbssoff + tbss;
		elf64tlsoff = tlsimage;
		elf64tlsfilesz = tfile;
		elf64tlsmemsz = tlsmemsz;
		elf64tlsalign = Tlsalign;
	}
}

/* A static PIE relocates itself: room for its table and its .dynamic. */
static void
layoutrela(Image *im)
{
	if(!pie || im->dynamic)
		return;
	relatab = (im->datalen + 7) & ~7L;
	im->datalen = relatab + 8 + 24*nrelative;
	/* DT_FLAGS_1 = DF_1_PIE, DT_NULL: marks the file a PIE and
	 * gives the C library's start-up a PT_DYNAMIC to find its
	 * load address by (with _DYNAMIC, below) */
	staticdyn = im->datalen;
	im->datalen += 32;
	elf64staticdynoff = staticdyn;
	elf64staticdynsz = 32;
}

/*
 * BSS is memory-only (NOBITS): accumulate size with tight 8-byte
 * packing, but do NOT append zeros to the file buffer. Each object's
 * bssbase is stored as an offset within the BSS region for now; after
 * the dynamic blob (if any) lands, it is relocated to
 * `datalen + relative` so BSS sits at the end of the RW LOAD and
 * p_memsz can exceed p_filesz.
 */
static void
layoutbss(Image *im)
{
	int i;

	im->bsslen = 0;
	for(i = 0; i < nobjfiles; i++){
		if(objfiles[i].bsslen == 0){
			objfiles[i].bssbase = 0;
			continue;
		}
		im->bsslen = (im->bsslen + 7) & ~7L;
		objfiles[i].bssbase = im->bsslen;	/* relative within BSS */
		im->bsslen += objfiles[i].bsslen;
	}
}

/* The headers, then the code: every segment's address is known. */
static void
layoutcode(Image *im)
{
	int i;

	im->hdrsz = im->dynamic
		? elf64hdrsizedyn(shared ? NULL : findinterp(), im->rodatalen > 0)
		: elf64hdrsize(im->datalen > 0 || im->bsslen > 0, im->rodatalen > 0);
	/* Text follows the ELF headers. Align actual virtual addresses,
	 * not just offsets into code[], before registering any symbols. */
	im->codelen = 0;
	for(i = 0; i < nobjfiles; i++){
		im->codelen = objalign((long)elf64base + im->hdrsz + im->codelen,
			objfiles[i].align[Obj6Code]) - (long)elf64base - im->hdrsz;
		objfiles[i].codebase = im->codelen;
		im->codelen += objfiles[i].codelen;
	}
	/* Dynamic links always get an RW LOAD (GOT/dynsym/.dynamic blob),
	 * even when the program itself has no globals or BSS. Passing
	 * hasrw=0 here zeroes seg_data_base and makes builddynblob emit
	 * DT_* VAs at offset 0 while elf64writedynsyms still maps .data at
	 * elf64database - builddynlayout then rejects the mismatch. */
	setseglayout(im->hdrsz, im->codelen, im->rodatalen,
		im->datalen > 0 || im->bsslen > 0 || im->dynamic);
}

/* The symbols the linker itself defines. */
static void
linkersyms(Image *im)
{
	addglobalsym("__init_array_start", Obj6Init, seg_data_base + im->initstart, 0, "<linker>");
	addglobalsym("__init_array_end", Obj6Init, seg_data_base + im->initend, 0, "<linker>");
	addglobalsym("__fini_array_start", Obj6Fini, seg_data_base + im->finistart, 0, "<linker>");
	addglobalsym("__fini_array_end", Obj6Fini, seg_data_base + im->finiend, 0, "<linker>");
	/* _DYNAMIC: the image's .dynamic - known once the dynamic blob is
	 * placed (a dynamic link), the minimal one of a static PIE, else no
	 * dynamic section at all (any address: nothing reads through it
	 * without a PT_DYNAMIC). Weak, like the rest of what the linker
	 * defines here. */
	addglobalsym("_DYNAMIC", Obj6Data,
		seg_data_base + (staticdyn >= 0 ? staticdyn : 0), 1, "<linker>");
	if(relatab >= 0){
		addglobalsym("__alef_rela_base", Obj6Data, seg_data_base + relatab, 0, "<linker>");
		addglobalsym("__alef_rela_start", Obj6Data, seg_data_base + relatab + 8, 0, "<linker>");
		addglobalsym("__alef_rela_end", Obj6Data,
			seg_data_base + relatab + 8 + 24*nrelative, 0, "<linker>");
	}else{
		addglobalsym("__alef_rela_base", Obj6Data, seg_data_base, 0, "<linker>");
		addglobalsym("__alef_rela_start", Obj6Data, seg_data_base, 0, "<linker>");
		addglobalsym("__alef_rela_end", Obj6Data, seg_data_base, 0, "<linker>");
	}
}

/* The address of a symbol of f. */
static long
symaddr(Image *im, Objfile *f, Obj6Sym *y)
{
	uint64_t base;

	if(y->section == Obj6Code)
		base = (uint64_t)elf64base + (uint64_t)im->hdrsz + (uint64_t)f->codebase;
	else if(y->section == Obj6Rodata)
		base = seg_rodata_base + (uint64_t)f->rodatabase;
	else
		base = seg_data_base + (uint64_t)objdatabase(f, y->section);
	return (long)base + y->offset;
}

/*
 * Register every global NOW so dyn-import discovery can tell a
 * same-link definition from a libc import. BSS addresses are still
 * provisional (bssbase is relative within the BSS region until the
 * file-backed RW image — including the dyn blob — is finalized);
 * they are patched in place below before relocation application.
 */
static void
registersyms(Image *im)
{
	Obj6Sym *y;
	int i, j;

	for(i = 0; i < nobjfiles; i++)
		for(j = 0; j < objfiles[i].nsyms; j++){
			y = &objfiles[i].syms[j];
			if(y->global)
				addglobalsym(y->name, y->section, symaddr(im, &objfiles[i], y),
					y->weak, objfiles[i].name);
		}
}

/* Dynamic-import discovery: for EVERY Reloc that resolves against
 * neither this project's own files nor the cross-file global
 * table, decide whether it's a legitimate system-libc import
 * (this file's own header has the full reasoning) or a genuine
 * error - unresolved BEFORE this point always fatal()s here
 * (`-d` not given: dynimports[] simply stays empty, same
 * behavior as before this feature existed at all). */
static void
importreloc(Objfile *f, Obj6Reloc *r)
{
	char *name = r->name;

	if(symfound(f, name))
		return;
	if(r->type == RelPC32 || r->type == RelPlt32)
		adddynimport(name, 1);
	else if(r->type == RelGotTpoff32){
		/* a thread-local variable of another module */
		adddynimport(name, 0);
		finddynimport(name)->istls = 1;
	}else{
		int isobj;

		/* Absolute relocations are data references.  Accept
		 * them when the selected shared library exports the
		 * symbol as an object; the export table, rather than a
		 * name whitelist, is the authoritative distinction. */
		if(findlibraryfor(name, &isobj) != NULL && isobj)
			adddynimport(name, 0);
		else if(findlibraryfor(name, &isobj) != NULL)
			/* the ADDRESS of an imported function (`= strncmp`,
			 * a callback argument): its call stub is the
			 * canonical address, as for any non-PIE exe */
			adddynimport(name, 1);
		else if(shared && r->type != RelPCRel32)
			/* defined by whatever loads this object:
			 * reached through the GOT or a symbolic
			 * pointer, R_X86_64_GLOB_DAT/64 */
			adddynimport(name, 0);
		else
			fatal("undefined symbol '%s' (not a function call, and not one "
				"of the dynamically exported data symbols), referenced "
				"in '%s'", name, f->name);
	}
}

/* Everything imported and exported. */
static void
dynamicsyms(Image *im)
{
	int i, j;

	for(i = 0; i < nobjfiles; i++)
		for(j = 0; j < objfiles[i].nrelocs; j++)
			importreloc(&objfiles[i], &objfiles[i].relocs[j]);
	/*
	 * _start's own real target - see buildstartstub()'s note.
	 * Only when the driver did not pass `-e`: then we synthesize
	 * `_start` that calls `__libc_start_main`.  With `-e` (Alef
	 * crt1.o + static libc.a) plus `-d` for host `.so`s, skip
	 * the host libc start helper — entry is the linked `_start`
	 * and dynimports are only for unresolved calls.
	 */
	if(im->entryname == NULL && !shared)
		adddynimport("__libc_start_main", 0);
	if(shared || exportdynamic){
		collectexports();
		if(versionscript != NULL)
			versionfilter();
		if(shared)
			markexportplt();
	}
}

/* The objects' bytes in their places. */
static void
loadsections(Image *im)
{
	int i;

	im->code = xmalloc(im->codelen);
	memset(im->code, 0, (size_t)im->codelen);
	im->data = im->datalen ? xmalloc(im->datalen) : NULL;
	im->rodata = im->rodatalen ? xmalloc(im->rodatalen) : NULL;
	if(im->data)
		memset(im->data, 0, (size_t)im->datalen);
	if(im->rodata)
		memset(im->rodata, 0, (size_t)im->rodatalen);
	for(i = 0; i < nobjfiles; i++){
		if(objfiles[i].codelen)
			memcpy(im->code+objfiles[i].codebase, objfiles[i].code, objfiles[i].codelen);
		if(objfiles[i].datalen)
			memcpy(im->data+objfiles[i].database, objfiles[i].data, objfiles[i].datalen);
		if(objfiles[i].rodatalen)
			memcpy(im->rodata+objfiles[i].rodatabase, objfiles[i].rodata, objfiles[i].rodatalen);
		if(objfiles[i].initlen)
			memcpy(im->data+objfiles[i].initbase, objfiles[i].init, objfiles[i].initlen);
		if(objfiles[i].finilen)
			memcpy(im->data+objfiles[i].finibase, objfiles[i].fini, objfiles[i].finilen);
		if(objfiles[i].tdatalen)
			memcpy(im->data+objfiles[i].tdatabase, objfiles[i].tdata, objfiles[i].tdatalen);
	}
}

/* A stub for every imported function, after the code; their GOT slots are
 * not placed yet: fillstubs(). */
static void
addstubs(Image *im)
{
	long fi, nfunc, pltsize;
	int i;

	nfunc = 0;
	for(i = 0; i < ndynimports; i++)
		if(dynimports[i].isfunc)
			nfunc++;

	/* PLT-style stubs (one per FUNCTION import) + the _start
	 * stub, appended to code[] - every ORIGINAL rel32 CALL a
	 * function import needs stays a plain, unchanged direct
	 * call, now just targeting one of these instead of a real
	 * function (resolvesym()'s own dynamic-import branch). */
	/*
	 * -shared binds lazily, as a shared object normally does (a
	 * function it names but never calls need not exist when it is
	 * loaded): a real PLT - PLT0 calling ld.so's resolver through
	 * GOT[1]/GOT[2], then per function `jmp *GOT[n]; push n; jmp
	 * PLT0`, each GOT slot starting at its own `push` - instead of
	 * the executable's bare 6-byte `jmp *GOT[n]` under BIND_NOW.
	 */
	pltsize = shared ? Lazyplt0size + Lazypltsize*nfunc : 6*nfunc;
	im->startstuboff = im->codelen + pltsize;
	im->code = realloc(im->code, im->codelen + pltsize + Startstubsize);
	if(im->code == NULL)
		fatal("out of memory (PLT stubs + _start)");
	fi = 0;
	for(i = 0; i < ndynimports; i++){
		unsigned char *stub;

		if(!dynimports[i].isfunc)
			continue;
		dynimports[i].stuboff = shared ? im->codelen + Lazyplt0size + Lazypltsize*fi
			: im->codelen + 6*fi;
		stub = im->code + dynimports[i].stuboff;
		stub[0] = 0xff; stub[1] = 0x25;	/* jmp [rip+disp32] */
		/* GOT offset not known yet (builddynblob() assigns it
		 * right below) - patched into `stub+2` right after. */
		fi++;
	}
	im->plt0off = im->codelen;
	im->codelen += pltsize;

	/* PLT stubs grew .text; recompute segment bases if needed -
	 * counting the _start stub too, which goes in right before
	 * the image is written: with segments on consecutive pages
	 * (a PIE), leaving it out moves .data under the writer */
	{
		uint64_t old_ro = seg_rodata_base, old_da = seg_data_base;

		setseglayout(im->hdrsz, im->codelen + (im->entryname == NULL && !shared ? Startstubsize : 0),
			im->rodatalen, im->datalen > 0 || im->bsslen > 0 || im->dynamic);
		adjustglobalsymbases(old_ro, old_da);
	}
}

static void
fillstubs(Image *im)
{
	int i;

	/* Now that every import's own gotoff is known (builddynblob()
	 * just assigned them), go back and fill in each stub's own
	 * disp32 (GOT slot address - seg_data_base+dynblobbase+gotoff
	 * - relative to the byte right after this 6-byte jmp). */
	for(i = 0; i < ndynimports; i++){
		unsigned char *stub;
		long gotaddr;

		if(!dynimports[i].isfunc)
			continue;
		stub = im->code + dynimports[i].stuboff;
		gotaddr = seg_data_base + dynblobbase + dynimports[i].gotoff;
		put32(stub+2, (uint32_t)(gotaddr - (elf64base + im->hdrsz + dynimports[i].stuboff + 6)));
		if(shared){
			long pltaddr = elf64base + im->hdrsz + dynimports[i].stuboff;

			stub[6] = 0x68;		/* push $n: its .rela.plt index */
			put32(stub+7, (uint32_t)((dynimports[i].gotoff - 24) / 8));
			stub[11] = 0xe9;	/* jmp PLT0 */
			put32(stub+12, (uint32_t)(elf64base + im->hdrsz + im->plt0off - (pltaddr + 16)));
		}
	}
	if(shared){
		unsigned char *p0 = im->code + im->plt0off;
		long p0addr = elf64base + im->hdrsz + im->plt0off;
		long gotplt = seg_data_base + dynblobbase;	/* .got.plt: blob offset 0 */

		p0[0] = 0xff; p0[1] = 0x35;	/* push GOT[1] */
		put32(p0+2, (uint32_t)(gotplt + 8 - (p0addr + 6)));
		p0[6] = 0xff; p0[7] = 0x25;	/* jmp *GOT[2] */
		put32(p0+8, (uint32_t)(gotplt + 16 - (p0addr + 12)));
		p0[12] = 0x0f; p0[13] = 0x1f; p0[14] = 0x40; p0[15] = 0x00;	/* nop */
	}
}

/* GOT, .dynsym, .dynamic and the rest ld.so reads, on pages of their own
 * after the data. */
static void
adddynamic(Image *im)
{
	unsigned char *blob;
	long bloblen;
	int i;

	/* Set BEFORE builddynblob() runs, not after: every address it
	 * computes internally (STRTAB/SYMTAB/HASH/PLTGOT/JMPREL/RELA
	 * and each individual RELA entry's own r_offset) has to be
	 * the REAL, final absolute one - this blob is appended AFTER
	 * whatever real global data this program already has of its
	 * own (datalen, right now, before the append below), so
	 * "seg_data_base + 0" is only correct when a program has NO
	 * data of its own at all. Found the hard way: a program with
	 * real global data (tests/link/dyn_data.l's own trigger)
	 * linked fine but crashed at load time - ld.so given wrong
	 * relocation offsets, silently corrupting whatever memory
	 * actually sat at the WRONG (too-low-by-datalen) address
	 * instead of ever touching the real GOT slots at all. */
	/* Start the dynamic structures at a page boundary. Once ld.so has
	 * applied eager relocations, this entire blob can become RELRO. */
	dynblobbase = (im->datalen + 4095) & ~4095L;
	dynhasrodata = im->rodatalen > 0;
	/* the program's own init/fini arrays too: ld.so runs a shared
	 * object's, and the C library's start-up reads an executable's
	 * from DT_INIT_ARRAY */
	initarray = seg_data_base + im->initstart;
	initarraysz = im->initend - im->initstart;
	finiarray = seg_data_base + im->finistart;
	finiarraysz = im->finiend - im->finistart;
	blob = builddynblob(&bloblen, &im->dynoff);

	fillstubs(im);

	im->data = im->data ? realloc(im->data, dynblobbase + bloblen) : xmalloc(dynblobbase + bloblen);
	if(im->data == NULL)
		fatal("out of memory (dynamic-linking structures)");
	if(dynblobbase > im->datalen)
		memset(im->data + im->datalen, 0, (size_t)(dynblobbase - im->datalen));
	memcpy(im->data + dynblobbase, blob, bloblen);
	free(blob);
	if(shared)
		/* lazy: each function's GOT slot starts at its PLT
		 * entry's `push` (ld.so adds the load bias) */
		for(i = 0; i < ndynimports; i++)
			if(dynimports[i].isfunc)
				put64(im->data + dynblobbase + dynimports[i].gotoff,
					(uint64_t)(elf64base + im->hdrsz + dynimports[i].stuboff + 6));
	im->datalen = (dynblobbase + bloblen + 4095) & ~4095L;
	im->data = realloc(im->data, im->datalen);
	if(im->data == NULL)
		fatal("out of memory (RELRO page padding)");
	memset(im->data + dynblobbase + bloblen, 0,
		(size_t)(im->datalen - dynblobbase - bloblen));
	im->dynoff += dynblobbase;
	{
		Globalsym *g = findglobalsym("_DYNAMIC");

		if(g != NULL && strcmp(g->fromfile, "<linker>") == 0)
			g->addr = seg_data_base + im->dynoff;
	}
}

/*
 * BSS follows every file-backed RW byte (initialized data + dyn blob).
 * bssbase was relative within the BSS region; make it an offset from
 * seg_data_base so symbols and relocs resolve to the loader-extended
 * tail of the RW LOAD (p_memsz > p_filesz). Then patch every BSS
 * Globalsym that was registered with a provisional address above.
 */
static void
placebss(Image *im)
{
	Globalsym *g;
	Obj6Sym *y;
	int i, j;

	im->bsslen = 0;
	for(i = 0; i < nobjfiles; i++)
		if(objfiles[i].bsslen != 0){
			im->bsslen = objalign(im->datalen + im->bsslen,
				objfiles[i].align[Obj6Bss] > 8 ? objfiles[i].align[Obj6Bss] : 8) - im->datalen;
			objfiles[i].bssbase = im->datalen + im->bsslen;
			im->bsslen += objfiles[i].bsslen;
		}

	for(i = 0; i < nobjfiles; i++)
		for(j = 0; j < objfiles[i].nsyms; j++){
			y = &objfiles[i].syms[j];
			if(y->global && y->section == Obj6Bss && (g = findglobalsym(y->name)) != NULL)
				g->addr = symaddr(im, &objfiles[i], y);
		}
}

/* The static PIE's own tables: layoutrela(). */
static void
fillrela(Image *im)
{
	if(relatab >= 0)
		put64(im->data + relatab, seg_data_base + (uint64_t)relatab);
	if(staticdyn >= 0){
		put64(im->data + staticdyn, 0x6ffffffb);		/* DT_FLAGS_1 */
		put64(im->data + staticdyn + 8, 0x08000000);	/* DF_1_PIE */
		put64(im->data + staticdyn + 16, 0);		/* DT_NULL */
		put64(im->data + staticdyn + 24, 0);
	}
}

/* The run-time relocation of the word at base+offset, which holds addr.
 * checkpie(): only writable data gets here. */
static void
addrelative(Image *im, Objfile *f, Obj6Reloc *r, long base, long addr)
{
	unsigned char *rela = relatab >= 0
		? im->data + relatab + 8 + 24*im->krelative++
		: im->data + dynblobbase + relativeoff + 24*im->krelative++;
	Dynimport *d = symfound(f, r->name) ? NULL :
		finddynimport(r->name);

	put64(rela+0, seg_data_base + (uint64_t)base + (uint64_t)r->offset);
	if(d != NULL){
		/* another module's symbol: its real address,
		 * not this image's stub or GOT slot */
		put64(rela+8, ((uint64_t)(1 + (d - dynimports)) << 32) | 1);	/* R_X86_64_64 */
		put64(rela+16, (uint64_t)r->addend);
	}else{
		put64(rela+8, 8);	/* R_X86_64_RELATIVE */
		put64(rela+16, (uint64_t)addr);
	}
}

/* sym(%rip), sym@GOTPCREL(%rip) and sym@PLT. */
static void
relocpcrel(Image *im, Objfile *f, Obj6Reloc *r, unsigned char *slot, long base, long addr)
{
	Dynimport *d = symfound(f, r->name) ? NULL :
		finddynimport(r->name);
	long p;

	if(d != NULL && !d->isfunc && r->type == RelPCRel32)
		fatal("'%s': direct PC-relative reference to '%s', which lives in "
			"another module; it must go through the GOT",
			objdesc(f), r->name);

	if(r->section == Obj6Code)
		p = elf64base + im->hdrsz + base;
	else if(r->section == Obj6Rodata)
		p = seg_rodata_base + base;
	else
		p = seg_data_base + base;
	if(shared && r->type == RelPlt32){
		Dynimport *pi = finddynimport(r->name);

		if(pi != NULL && pi->preempt)
			addr = elf64base + im->hdrsz + pi->stuboff + r->addend;
	}
	{
		Dynexport *e = d == NULL && shared &&
			r->type == RelGotPCRel32 ?
			finddynexport(r->name) : NULL;

		if(e != NULL && e->gotoff >= 0){
			/* markexportgot(): through its real GOT slot */
			addr = seg_data_base + dynblobbase + e->gotoff +
				r->addend;
			patchpcrel(slot, r->type, addr,
				p + r->offset, 1, f, r->name);
			return;
		}
	}
	if(d != NULL && d->isfunc && d->agotoff >= 0 &&
	   r->type == RelGotPCRel32){
		/* markfuncaddrgot(): the real address, from the GOT */
		patchpcrel(slot, r->type,
			seg_data_base + dynblobbase + d->agotoff + r->addend,
			p + r->offset, 1, f, r->name);
		return;
	}
	patchpcrel(slot, r->type, addr,
		p + r->offset, d != NULL && !d->isfunc,
		f, r->name);
}

/* sym@GOTTPOFF(%rip): a thread-local variable through the GOT. */
static void
relocgottpoff(Image *im, Objfile *f, Obj6Reloc *r, unsigned char *slot, long base, long addr)
{
	Dynimport *d = symfound(f, r->name) ? NULL :
		finddynimport(r->name);
	Tlsgot *tg = d == NULL && shared ? findtlsgot(r->name) : NULL;
	long p = elf64base + im->hdrsz + base + r->offset;
	long var = addr - r->addend;

	if(d != NULL){
		/* another module's: resolvesym() gave its GOT entry */
		put32(slot, (uint32_t)(addr - p));
		return;
	}
	if(tlsmemsz == 0 || var < (long)(seg_data_base + tlsimage) ||
	   var >= (long)(seg_data_base + tlsimage + tlsmemsz))
		fatal("'%s' is not a thread-local variable (referenced as one in '%s')",
			r->name, objdesc(f));
	if(tg != NULL){
		long gotaddr = seg_data_base + dynblobbase + tg->gotoff;
		unsigned char *rela = im->data + dynblobbase + tg->relaoff;

		put32(slot, (uint32_t)(gotaddr + r->addend - p));
		put64(rela+0, (uint64_t)gotaddr);
		put64(rela+8, R_X86_64_TPOFF64);
		put64(rela+16, (uint64_t)(var - (long)(seg_data_base + tlsimage)));
		return;
	}
	/* it ends up in this executable: back to local-exec,
	 * `add sym@gottpoff(%rip), %r` -> `add $tpoff, %r` */
	if(slot[-2] != 0x03 || (slot[-1] & 0xc7) != 0x05 ||
	   (slot[-3] != 0x48 && slot[-3] != 0x4c))
		fatal("'%s': GOTTPOFF reference to '%s' is not an add",
			objdesc(f), r->name);
	slot[-3] = slot[-3] == 0x4c ? 0x49 : 0x48;
	slot[-1] = (unsigned char)(0xc0 | ((slot[-1] >> 3) & 7));
	slot[-2] = 0x81;
	put32(slot, (uint32_t)(var - (long)(seg_data_base + tlsimage) -
		((tlsmemsz + Tlsalign - 1) & ~(Tlsalign - 1L))));
}

static void
relocate(Image *im, Objfile *f, Obj6Reloc *r)
{
	unsigned char *slot;
	long addr, base, pcrel;

	addr = resolvesym(f, r->name, im->hdrsz);
	/* Obj6Reloc's own note (obj6.h): a real, self-referencing
	 * static table's own element address (`&arr[i]` as a
	 * GLOBAL initializer, native.c's own globalinitval()) -
	 * `addend` is 0 for every OTHER real reloc (a plain
	 * symbol's own bare address), so this is a no-op for
	 * those. */
	addr += r->addend;
	base = r->section == Obj6Code ? f->codebase :
		objdatabase(f, r->section);
	if(r->section == Obj6Code)
		slot = im->code + base + r->offset;
	else if(r->section == Obj6Rodata)
		slot = im->rodata + base + r->offset;
	else
		slot = im->data + base + r->offset;
	switch(r->type){
	case RelAbs32:
		put32(slot, (uint32_t)addr);
		break;
	case RelAbs64:
		put64(slot, (uint64_t)addr);
		if(pie)
			addrelative(im, f, r, base, addr);
		break;
	case RelPC32:
		/*
		 * six.h's own Reloc note: "the last 4 bytes are a
		 * rel32 relative to the byte right after this
		 * instruction" - `offset` is the START of that
		 * 4-byte field (asm6.c's own `pc + len - 4`, see
		 * its header), so the reference point is this same
		 * absolute position PLUS 4, exactly mirroring
		 * asm6.c's own already-correct single-file
		 * computation, just against the MERGED file's own
		 * final base instead of a same-file one.
		 */
		pcrel = addr - (elf64base + im->hdrsz + f->codebase + r->offset + 4);
		put32(slot, (uint32_t)pcrel);
		break;
	case RelPCRel32:
	case RelGotPCRel32:
	case RelPlt32:
		relocpcrel(im, f, r, slot, base, addr);
		break;
	case RelRiscvHi20:
		checkriscv(f, r, addr);
		riscv_patch_hi20(slot, (uint64_t)addr);
		break;
	case RelRiscvLo12I:
		riscv_patch_lo12i(slot, (uint64_t)addr);
		break;
	case RelRiscvJal:
		/* RISC-V: relative to insn START, not end (+0 not +4). */
		pcrel = addr - (elf64base + im->hdrsz + f->codebase + r->offset);
		checkriscv(f, r, pcrel);
		riscv_patch_jal(slot, (int32_t)pcrel);
		break;
	case RelRiscvBranch:
		pcrel = addr - (elf64base + im->hdrsz + f->codebase + r->offset);
		checkriscv(f, r, pcrel);
		riscv_patch_branch(slot, (int32_t)pcrel);
		break;
	case RelRiscvPcrelHi20:
	case RelRiscvPcrelLo12I:
		/* S + A - P; the lo12's addend already points P
		 * back at its auipc */
		pcrel = addr - (elf64base + im->hdrsz + f->codebase + r->offset);
		if(pcrel != (long)(int32_t)pcrel)
			fatal("'%s': PC-relative reference to '%s' out of 32-bit range",
				objdesc(f), r->name);
		if(r->type == RelRiscvPcrelHi20)
			riscv_patch_hi20(slot, (uint64_t)pcrel);
		else
			riscv_patch_lo12i(slot, (uint64_t)pcrel);
		break;
	case RelGotTpoff32:
		relocgottpoff(im, f, r, slot, base, addr);
		break;
	case RelTpoff32:
		/* the TLS block ends at the thread pointer */
		if(tlsmemsz == 0 || addr < (long)(seg_data_base + tlsimage) ||
		   addr >= (long)(seg_data_base + tlsimage + tlsmemsz))
			fatal("'%s' is not a thread-local variable (referenced as one in '%s')",
				r->name, f->name);
		put32(slot, (uint32_t)(addr - (long)(seg_data_base + tlsimage) -
			((tlsmemsz + Tlsalign - 1) & ~(Tlsalign - 1L))));
		break;
	default:
		fatal("unknown relocation type (%d) in '%s'",
			r->type, f->name);
	}
}

/*
 * -m mapfile: an optional, real address <-> symbol listing (one
 * per line: hex address, section, global/local, name, source
 * file) - not needed for correctness, purely a debugging aid
 * (matching a real linker's own `-Map` output) for exactly the
 * situation that motivated adding it: a crash address inside a
 * program this large (real, unmodified Lua 5.4) with no other
 * way to tell which real function it falls inside, this linker's
 * own output carrying no symbol table of its own at all.
 */
static void
writemap(Image *im)
{
	FILE *mf;
	Objfile *f;
	Obj6Sym *y;
	int i, j;

	mf = fopen(im->mappath, "w");
	if(mf == NULL)
		fatal("'%s': %s", im->mappath, strerror(errno));
	for(i = 0; i < nobjfiles; i++){
		f = &objfiles[i];
		for(j = 0; j < f->nsyms; j++){
			y = &f->syms[j];
			fprintf(mf, "%016lx %s %s %s (%s)\n", symaddr(im, f, y),
				y->section == Obj6Code ? "code" :
					(y->section == Obj6Bss ? "bss" :
					 (y->section == Obj6Rodata ? "rodata" : "data")),
				y->global ? "global" : "local", y->name, f->name);
		}
	}
	if(fclose(mf) != 0)
		fatal("'%s': %s", im->mappath, strerror(errno));
}

/* Where the program starts, from the beginning of the code. */
static long
entrypoint(Image *im)
{
	Globalsym *mainsym;
	Dynimport *lsm;

	mainsym = findglobalsym(im->entryname != NULL ? im->entryname : "main");
	if(!shared && (mainsym == NULL || mainsym->section != Obj6Code))
		fatal("no '%s' symbol found (global, in code) among the input "
			"files", im->entryname != NULL ? im->entryname : "main");

	if(shared)
		return 0;	/* no entry point: ld.so runs DT_INIT_ARRAY */
	if(!im->dynamic || im->entryname != NULL)
		/* with -d, dynimports for host .so and the entry from `-e`
		 * (typically Alef crt1 `_start`) */
		return mainsym->addr - (elf64base + im->hdrsz);
	lsm = finddynimport("__libc_start_main");
	buildstartstub(im->code+im->startstuboff, elf64base+im->hdrsz+im->startstuboff,
		mainsym->addr, seg_data_base+dynblobbase+lsm->gotoff);
	/* codelen only grew by the PLT stubs' own bytes above - the
	 * _start stub itself (already accounted for in the buffer's
	 * own allocation size, xmalloc/realloc above) still needs to
	 * be included here too, or elf64writedynsyms() silently
	 * writes codelen bytes and never reaches these last
	 * Startstubsize ones at all. */
	im->codelen += Startstubsize;
	return im->startstuboff;
}

static void
writeelf(Image *im)
{
	Elf64Sym *elfsyms;
	int nelfsyms;
#ifdef ALEF_FEATURE_DWARF
	DwarfCU *cus;
	int ncus;
#endif
	unsigned char *dwarfinfo, *dwarfabbrev, *dwarfline, *dwarfstr;
	long dwarfinfosz, dwarfabbrevsz, dwarflinesz, dwarfstrsz;
	long entryoff;

	if(im->stripsyms){
		elfsyms = NULL;
		nelfsyms = 0;
	}else
		/* globalsyms[].addr is an absolute virtual address, so the
		 * sentinel ending the last function must use that same domain. */
		nelfsyms = buildelfsyms(&elfsyms, elf64base + im->hdrsz + im->codelen);

#ifdef ALEF_FEATURE_DWARF
	elfhdrsz = im->hdrsz;
	ncus = builddwarfcus(&cus, elfcodeaddr, 0);
	dwarfinfo = dwarfabbrev = dwarfline = dwarfstr = NULL;
	dwarfinfosz = dwarfabbrevsz = dwarflinesz = dwarfstrsz = 0;
	if(ncus > 0 && dwarf_build(cus, ncus, 8, &dwarfinfo, &dwarfinfosz,
	    &dwarfabbrev, &dwarfabbrevsz, &dwarfline, &dwarflinesz,
	    &dwarfstr, &dwarfstrsz) != 0)
		fatal("out of memory building DWARF line info");
#else
	dwarfinfo = dwarfabbrev = dwarfline = dwarfstr = NULL;
	dwarfinfosz = dwarfabbrevsz = dwarflinesz = dwarfstrsz = 0;
#endif

	/* after the symbols: the _start stub it adds is not in them */
	entryoff = entrypoint(im);
	if(im->dynamic){
		if(elf64writedynsyms(im->outpath, im->code, im->codelen, entryoff,
			im->rodata, im->rodatalen,
			im->data, im->datalen,
			im->finiend, im->bsslen, im->dynoff,
			shared ? NULL : findinterp(), elfsyms, nelfsyms,
			dwarfinfo, dwarfinfosz, dwarfabbrev, dwarfabbrevsz,
			dwarfline, dwarflinesz, dwarfstr, dwarfstrsz, im->machine) != 0)
			fatal("elf64writedynsyms('%s'): %s", im->outpath, strerror(errno));
	}else{
		if(elf64writesyms(im->outpath, im->code, im->codelen, entryoff,
			im->rodata, im->rodatalen,
			im->data, im->datalen,
			im->finiend, im->bsslen, elfsyms, nelfsyms,
			dwarfinfo, dwarfinfosz, dwarfabbrev, dwarfabbrevsz,
			dwarfline, dwarflinesz, dwarfstr, dwarfstrsz, im->machine) != 0)
			fatal("elf64writesyms('%s'): %s", im->outpath, strerror(errno));
	}
}

static void
elfimage(Image *im)
{
	int i, j;

	if(pie){
		checkpie();
		if(!im->dynamic && nrelative > 0 && !objfilesreference("__alef_rela_start"))
			fatal("-pie without -d: %ld absolute addresses need relocating at start-up, "
				"but no linked start code applies __alef_rela_start..__alef_rela_end",
				nrelative);
	}
	layoutsections(im);
	layouttls(im);
	layoutrela(im);
	layoutbss(im);
	layoutcode(im);
	linkersyms(im);
	registersyms(im);
	if(im->dynamic)
		dynamicsyms(im);

	loadsections(im);
	if(im->dynamic){
		addstubs(im);
		adddynamic(im);
	}
	placebss(im);
	if(shared || exportdynamic)
		fillexports(im->data);
	fillrela(im);
	for(i = 0; i < nobjfiles; i++)
		for(j = 0; j < objfiles[i].nrelocs; j++)
			relocate(im, &objfiles[i], &objfiles[i].relocs[j]);
	if(im->krelative != nrelative)
		fatal("internal: %ld R_X86_64_RELATIVE entries reserved, %ld filled",
			nrelative, im->krelative);

	if(im->mappath != NULL)
		writemap(im);
	writeelf(im);
}

#endif /* ALEF_FEATURE_ELF */

int
main(int argc, char *argv[])
{
	static Image image;
	Image *im = &image;
	int i;

	argv0 = argv[0];
	libcpath = getenv("ALEF6LLIBC");
	if(libcpath != NULL && libcpath[0] == 0)
		libcpath = NULL;
	/* CP/M's own real convention for a .com file - linkbin()'s own
	 * header comment has the full story; overridable via --org= for
	 * any other bare-metal target this flag serves later. */
	im->orgaddr = 0x100;
	/*
	 * Default matches every existing invocation that never passes
	 * -march (every test/Makefile rule that links amd64 code) -
	 * identical behavior to before this flag existed at all
	 * (the table-driven toolchain's implementation: alef-ld used to
	 * hardcode EM_X86_64 unconditionally, the same value this default
	 * now produces).
	 */
#ifdef ALEF_FEATURE_ELF
	im->machine = Elf64MachineX86_64;
#else
	im->machine = 0;
#endif

	for(i = 1; i < argc; i++)
		option(im, argc, argv, &i);
	if(im->outpath == NULL || nobjfiles == 0)
		usage();
#ifdef ALEF_FEATURE_ELF
	setmodes(im);
#endif

	resolvearchives();
#ifdef ALEF_FEATURE_ELF
	for(i = 0; i < nobjfiles; i++)
		if(objfiles[i].elfinput && (im->rawformat || im->machine != Elf64MachineX86_64))
			fatal("'%s': x86-64 ELF object requires an x86-64 ELF output", objfiles[i].name);
#endif

	if(ndefsyms && !im->rawformat)
		fatal("--defsym needs --format=bin");
	if(debugpath != NULL && !im->rawformat)
		fatal("--debug needs --format=bin");
	if(im->rawformat){
		rawimage(im);
		return 0;
	}
#ifdef ALEF_FEATURE_ELF
	elfimage(im);
	return 0;
#else
	fatal("alef-ld: ELF output not built into this binary; use --format=bin");
	return 1;
#endif
}
