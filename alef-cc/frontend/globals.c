/*
 * This file does not exist in Plan9-Archive/alef. There, main.c was
 * the one translation unit that `#define`d Extern to nothing before
 * including globl.h, turning every `Extern T x;` declaration in that
 * header into a real definition - relying on old-style C "tentative
 * definition" merging (see the -fcommon note in the Makefile) to
 * quietly coexist with the few globals that also have a dedicated,
 * sized, initialized definition elsewhere: not[]/inverted[] in
 * misc.c, sclass[] in decl.c, typeasgn[] in tcom.h (included by
 * type.c), treeop[]/strtype[] (declared `extern` outright in globl.h,
 * outside the Extern mechanism entirely - defined in misc.c/type2.c).
 *
 * This port's test binaries deliberately do NOT link main.o (see the
 * note by $(SRCS) in the Makefile: it defines main()/diag()/warn()/
 * fatal()/yyerror(), which each test_<name>.c stubs out itself to run
 * in isolation) - but they still need real storage for whichever of
 * these globals the ported files they *do* link happen to touch
 * (decl.o's flag[], type.o's builtype[], ...). Splitting "own the
 * shared global storage" out of main.c into its own file, linked into
 * every test the same way misc.o/decl.o/... are (via $(ALEFLIB)),
 * gives every test binary that storage without also dragging in the
 * driver and everything *it* needs.
 *
 * Written out explicitly (one real definition per global), rather
 * than repeating main.c's `#define Extern`-to-nothing trick, so this
 * file's own tentative definitions never overlap the four globals
 * above that already have a dedicated, differently-sized home: with
 * -fcommon, a same-named tentative definition here would still link,
 * but only by making the linker go hunt for the "real" one across the
 * whole archive - silently pulling decl.o/type.o/misc.o into test
 * binaries that never asked for them, and, transitively, everything
 * *those* need. Explicit definitions avoid creating that tentative
 * definition in the first place.
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "parl.h"
#define Extern extern
#include "globl.h"

int	Owarn;
int	Scope;
int	acid;
Type*	adtbfun;
int	agundecl;
int	Sasm;
char	gnureg[16];
int	constflags;
Ldconst*	ldconsts;
int	nldconsts;
int	cmode;
Symtab*	csymtab;
int	paramscope;
int	gnuweak;
char	gnualias[128];
Alias*	aliases;
int	naliases;
Biobuf*	bin;
Tinfo*	block[Sdepth];
Tinfo*	blocktail[Sdepth];
Node*	buildadt;
Type*	builtype[Ntype];
int	chks;
int	constdecimal;
/*
 * Set by cemit.c wherever it emits a reference to something declared
 * in include/compat/alefrt.h (AlefChan, ALEF_*, terminate(),
 * ALEFcheck) - see cemit_finish()'s own note on why the include line
 * itself has to stay conditional on this instead of unconditional:
 * plain C input (no proc/task/chan/alt/check) has no business
 * requiring this project's own runtime header at all.
 */
int	needrt;
Node*	curfunc;
Hist*	ehist;
char*	file;
char	flag[256];
ulong	frame;
int	frsize;
Hist*	hist;
int	iline;
int	inbase;
int	incrit;
int	inpar;
char*	itab[1];
long	line;
long	srcposline;
int	srcposcol;
int	keepcpplines;
ulong	maxframe;
int	nerr;
int	newflag;
ulong	nopconv[Ntype];
ulong	params;
Type*	parent;
int	privreg;
Node*	rfun[Ntype];
Node*	rnode;
int	setbase;
Node*	sfun[Ntype];
Stats	stats;
ulong	stmp;
String*	strdat;
char	symbol[1024];
int	txtprof;
int	veccnt;
char	wd[Strsize];
Biobuf	ao;
Altrec*	altrec;
Sym*	polyptr;
Sym*	polysig;
Sym*	polysz;
Type*	polyshape;
Node*	swstack;
Node*	blockinits;
int	typedefqual;
Node*	latetemps;
int	bodytyping;
Type*	curdecltype;
Type*	curtypedef;
Dynt*	dynhash[NDYHASH];

/* Synthesized for runtime */
Node*	procnode;
Node*	allocnode;
Node*	challocnode;
Node*	chvallocnode;	/* a variant-protocol channel: chan(T1, T2, ...) */
Node*	chunallocnode;
Node*	crcvnode;
Node*	csndnode;
Node*	doselect;
Node*	varselect;
Node*	exitnode;
char*	curfile;
Node*	terminatenode;
Node*	libcexitnode;
Node*	ginode;
Node*	gonode;
Node*	pdonenode;
Node*	pexitnode;
Node*	pforknode;
Node*	parnode;
Node*	locknode;
Node*	unlocknode;
Node*	guardenternode;
Node*	guardleavenode;
Node*	selrecv;
Node*	selsend;
Node*	sendnode;
Node*	tasknode;
Node*	unallocnode;
Node*	movenode;
Node*	alefsig;
Node*	checknode;

int	cstrict;	/* -std=cNN (ISO) rather than gnuNN */
int	cver = 2017;	/* language standard year: 1989, 1999, 2011, 2017 or 2023 */
Thunk*	pendingthunks;
ParArm*	pendingpararms;
