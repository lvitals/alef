/*
 * The Z80 family's instruction selector (select.c) and what each
 * processor's backend hands it. The family's processors are separate
 * architectures with a backend each (backend/8080, z80, z180, ez80, r800,
 * z280), inheriting from the processor they descend from the way their
 * isa/tables/<cpu>.tab do: select.c emits Intel 8080 code on its own,
 * the 8080's hooks (i8080_cpu) keep it there, and every descendant starts
 * from its parent's hooks and replaces the sequences its processor does
 * better (z80_cpu: the IX frame, LDIR, DJNZ, SBC HL, CB shifts).
 */
#ifndef ALEF_ZSEL_H
#define ALEF_ZSEL_H

typedef struct ZCpu ZCpu;
struct ZCpu {
	/* the frame pointer: HL = frame + off (clobbers BC) */
	void	(*addr)(long off);
	/* (frame+off) .. (frame+off+n-1) are (ix+d) operands; nil: never */
	int	(*near)(long off, int n);
	/* after the function's label: save the caller's frame, frame = SP */
	void	(*enter)(void);
	/* return from a function, keeping HL (the result); with tail, drop
	 * the frame and jump to the function named instead (Alef's become) */
	void	(*leave)(const char *tail);
	/* copy BC (> 0) bytes from (HL) to (DE); HL and DE end past them */
	void	(*copy)(void);
	/* B -= 1, back to label l while B != 0; keeps the carry */
	void	(*loop)(long l);
	/* HL -= DE */
	void	(*sub)(void);
	/* the flags of HL - DE: Z for equality when eq, else the borrow in C */
	void	(*cmp)(int eq);
	/* Z when HL == DE, HL kept (clobbers A, BC) */
	void	(*eq)(void);
	/* HL >>= 1, by sign */
	void	(*shr)(IrSign sign);
	/* HL = HL * DE, the low word (signed or not) */
	void	(*mul)(void);
	/* optional: L = L * E, the low byte (an i8 product: signed or not,
	 * its low byte is that of the unsigned 8x8 product); nil: mul */
	void	(*mul8)(void);
	/* HL = HL / DE, or HL % DE, by sign; nil: the runtime's routines */
	void	(*div)(IrSign sign, int mod);
	/* optional, for a near (frame+off): the 16-bit rr ("hl"/"de") =
	 * (frame+off), (frame+off) = HL, push frame+off - each returns 1
	 * when it emitted the one instruction its processor has for it */
	int	(*ldword)(const char *rr, long off);
	int	(*stword)(long off);
	int	(*pushaddr)(long off);
	/* Z set when bit k (0-15) of HL is clear */
	void	(*bit)(int k);
	/* SET/RES b,r (the CB bit operations) */
	int	cbbits;
	/* the frame is addressed from SP (HL = SP + k), with no frame
	 * pointer to keep, in every function whose SP does not move at run
	 * time (no alloca); addr/enter/leave serve only those that do */
	int	spframe;
	/* IX and IY exist (inline asm operands and clobbers) */
	int	indexregs;
};

/* each processor's hooks: its parent's, with its own sequences */
void	i8080_cpu(ZCpu*);
void	z80_cpu(ZCpu*);
void	z180_cpu(ZCpu*);
void	ez80_cpu(ZCpu*);
void	r800_cpu(ZCpu*);
void	z280_cpu(ZCpu*);

/* the selector, for the processor whose hooks are given */
int	zsel_irsupports(const ZCpu*, const CompilationContext*, const IrFunction*);
void	zsel_irfunc(const ZCpu*, const CompilationContext*, const IrFunction*);
void	zsel_irglobal(const ZCpu*, const CompilationContext*, const IrGlobal*);
void	zsel_print(const ZCpu*, const CompilationContext*, const IrModule*, char*);
void	zsel_toplevelasm(const ZCpu*, const CompilationContext*, const char*);

/* the peephole pass over a function's text (peep.c): its new length;
 * zsel_cellsafe[256 + d]: (ix+d) is a byte of a temporary or argument of
 * at most 16 bits - nothing reaches it through a pointer */
extern uchar	zsel_cellsafe[512];
/* zsel_cellentry[256 + d]: the register (its letter) that holds the byte
 * (ix+d) when the function is entered - a parameter passed in a register
 * and pushed first thing - or 0 */
extern char	zsel_cellentry[512];
long	zsel_peephole(char *text, long len);
/* the IX frame cut to what the function's text uses (peep.c) */
long	zsel_trimframe(char *text, long len);
/* repeated code of a unit shared by calls (outline.c): text may move */
long	zsel_outline(char **text, long len, long *cap, int spframe);
long	zsel_outline_alias(char **text, long len, long *cap);
/* the IX frame made and dropped by runtime calls (peep.c) */
long	zsel_framecalls(char *text, long len);

/* for the hooks: append assembly, take a fresh label (__z80_L<n>) */
void	zsel_emit(char *fmt, ...);
long	zsel_newlabel(void);

/*
 * One processor's Backend: the selector with that processor's hooks.
 * ZBACKEND(z180, TARGET_ARCH_Z180) defines z180_backend.
 */
#define ZBACKEND(cpu, archid)							\
static const ZCpu *cpu##_hooks(void)						\
{										\
	static ZCpu h;								\
	static int done;							\
										\
	if(!done) {								\
		cpu##_cpu(&h);							\
		done = 1;							\
	}									\
	return &h;								\
}										\
static int cpu##_irsupports(const CompilationContext *c, const IrFunction *f)	\
{ return zsel_irsupports(cpu##_hooks(), c, f); }				\
static void cpu##_irfunc(const CompilationContext *c, const IrFunction *f)	\
{ zsel_irfunc(cpu##_hooks(), c, f); }						\
static void cpu##_irglobal(const CompilationContext *c, const IrGlobal *g)	\
{ zsel_irglobal(cpu##_hooks(), c, g); }					\
static void cpu##_print(const CompilationContext *c, const IrModule *u, char *p)	\
{ zsel_print(cpu##_hooks(), c, u, p); }					\
static void cpu##_toplevelasm(const CompilationContext *c, const char *t)	\
{ zsel_toplevelasm(cpu##_hooks(), c, t); }				\
const Backend cpu##_backend = {							\
	archid, cpu##_irsupports, cpu##_irfunc, cpu##_irglobal, nil, cpu##_print,	\
	cpu##_toplevelasm, 0							\
}

#endif
