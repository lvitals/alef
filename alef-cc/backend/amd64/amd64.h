/*
 * The amd64 backend's private interface, shared by its parts:
 *
 *   emit.c     the instruction stream (six.h's Inst chain), the unit's
 *              function and data tables, data layout (IrGlobal), and the
 *              Backend descriptor;
 *   select.c   Alef IR instruction selection, with the System V calling
 *              convention, SSE/x87 arithmetic and GNU inline asm;
 *   peep.c     cleanup of each function's instructions;
 *   listing.c  assembly text for alef-as (-S);
 *   object.c   the relocatable object (obj6) and the standalone ELF
 *              executable.
 *
 * The backend links into alef-cc next to the others, so every file-scope
 * name the parts share is spelled with an amd64_ prefix (the defines
 * below); the code keeps the short names.
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include <stdio.h>	/* the listing's own FILE, fopen, fclose: real text
			 * output, not Biobuf/print() */
#include <string.h>
#include "six.h"
#include "../../../objfmt/elf64.h"
#include "../../../objfmt/obj6.h"
#include "../backend.h"
#include "../../middle/ir.h"
#include "isa_target.h"
#include "../../../alef-as/asmlib.h"

#define sixfirst amd64_sixfirst
#define sixlast amd64_sixlast
#define curtarget amd64_curtarget
#define curopts amd64_curopts
#define curunit amd64_curunit
#define NativeTarget amd64_NativeTarget
#define argregs amd64_argregs
#define floatargregs amd64_floatargregs
#define funcs amd64_funcs
#define nfuncs amd64_nfuncs
#define globals amd64_globals
#define nglobals amd64_nglobals
#define datarelocs amd64_datarelocs
#define ndatarelocs amd64_ndatarelocs
#define data amd64_data
#define datalen amd64_datalen
#define rodata amd64_rodata
#define rodatalen amd64_rodatalen
#define tdata amd64_tdata
#define tdatalen amd64_tdatalen
#define bsslen amd64_bsslen
#define tbsslen amd64_tbsslen
#define linetab amd64_linetab
#define nlinetab amd64_nlinetab
#define mainlabel amd64_mainlabel
#define nextlabel amd64_nextlabel
#define sixinst amd64_sixinst
#define sixreg amd64_sixreg
#define sixconst amd64_sixconst
#define sixjump amd64_sixjump
#define sixlabel amd64_sixlabel
#define zero_gpr amd64_zero_gpr
#define newlabel amd64_newlabel
#define funcbyname amd64_funcbyname
#define labelfunc amd64_labelfunc
#define funclabel amd64_funclabel
#define recordline amd64_recordline
#define markdefined amd64_markdefined
#define globalbyname amd64_globalbyname
#define globaloff amd64_globaloff
#define globaladdr amd64_globaladdr
#define dataref amd64_dataref
#define tlsdefinedhere amd64_tlsdefinedhere
#define symvis amd64_symvis
#define naliases amd64_naliases
#define setunit amd64_setunit
#define definedhere amd64_definedhere
#define irmovmem amd64_irmovmem

/* The unit being compiled: set by every entry point (setunit()). */
extern const Target *curtarget;
extern const CodegenOptions *curopts;
/* print/finish only: the unit's symbol attributes and aliases */
extern const IrModule *curunit;
extern const IsaTarget *NativeTarget;
extern int argregs[6];
extern int floatargregs[8];

/* The instruction stream and its labels (emit.c). */
extern Inst *sixfirst, *sixlast;
extern long nextlabel;
/* the label of Alef's/C's `main`, -1 until one is emitted */
extern long mainlabel;

/* Functions this unit calls or defines, by IR name (emit.c). */
typedef struct Funcent Funcent;
struct Funcent {
	char *name;	/* the IR name */
	long label;
	int defined;
	int global;
	int namenext;	/* next funcs[] index in the name bucket, -1 = end */
};
extern Funcent *funcs;
extern int nfuncs;

/* Data this unit defines, by IR name, and its segments (emit.c). */
typedef struct Globalent Globalent;
struct Globalent {
	long offset;
	long size;
	int global;
	int section;	/* Obj6Data, Obj6Bss, or Obj6Rodata */
	char *name;
	int namenext;	/* next globals[] index in the `name` bucket, -1 = end */
};
extern Globalent *globals;
extern int nglobals;
extern unsigned char *data, *rodata, *tdata;
extern long datalen, bsslen, rodatalen, tdatalen, tbsslen;

/* Data words holding an address resolved at link or encode time. */
enum { RelocFunc, RelocData };
typedef struct Datareloc Datareloc;
struct Datareloc {
	long dataoff;
	char *name;	/* the target's IR name */
	int kind;	/* RelocFunc or RelocData */
	long addend;
};
extern Datareloc *datarelocs;	/* grows as needed (queuedatareloc()) */
extern int ndatarelocs;

/* (label, source line) pairs for the line table (emit.c). */
enum { Maxlinetab = 65536 };
typedef struct Lineent Lineent;
struct Lineent {
	long label;
	int srcline;
};
extern Lineent *linetab;
extern int nlinetab;

Inst *sixinst(int op, int width);
Inst *sixreg(int op, int width, int dstreg, int srcreg);
Inst *sixconst(int op, int width, int dstreg, long ival);
Inst *sixjump(int op, long label);
Inst *sixlabel(long label);
void zero_gpr(int width, int reg);
long newlabel(void);
int funcbyname(const char *name);
int labelfunc(long id);
long funclabel(const char *name);
void recordline(long srcline);
void markdefined(const char *name, int isglobal);
int globalbyname(const char *name);
long globaloff(const char *name, long size, long align, void *bytes, int isglobal);
long globaladdr(const IrGlobal *d);
void dataref(Adres *a, char *name, long addr);
int tlsdefinedhere(char *name);
int symvis(const char *name);
int naliases(void);
void setunit(const CompilationContext *c);
int definedhere(char *name);
void irmovmem(int op, int width, int reg, int base, long off, int load);
void amd64_peep(Inst *first, long lo, long hi, unsigned long long result);
void amd64_irglobal(const CompilationContext *c, const IrGlobal *g);
void amd64_print(const CompilationContext *c, const IrModule *unit, char *path);
void amd64_finish(const CompilationContext *c, const IrModule *unit, char *path);
int amd64_irsupports(const CompilationContext *c, const IrFunction *f);
void amd64_irfunc(const CompilationContext *c, const IrFunction *f);
