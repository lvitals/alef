/*
 * makecontext() for x86_64 (see ucontext.s): `func` runs on uc_stack
 * with up to six integer arguments in registers, and returns into
 * __alef_ctx_start, which resumes uc_link (or exits when it is nil).
 *
 * Needs the GNU/BSD mcontext_t (gregs[] + REG_*), not the opaque
 * XOPEN-only shape. unix.mk only sets _XOPEN_SOURCE.
 */
#define _GNU_SOURCE
#include <ucontext.h>
#include <stdarg.h>
#include <stdint.h>

void __alef_ctx_start(void);

void
makecontext(ucontext_t *uc, void (*func)(), int argc, ...)
{
	/*
	 * Indices into uc_mcontext.gregs[] (bits/signal.h REG_*). Spelled
	 * as literals so a self-referential `#define REG_RDI REG_RDI` is
	 * not required of alefc's preprocessor (Plan 9 treats `_` as `.`
	 * in names; that macro form is a gcc-ism).
	 */
	enum {
		GRdi = 8,
		GRsi = 9,
		GRbx = 11,
		GRdx = 12,
		GRcx = 14,
		GRsp = 15,
		GRip = 16,
		GR8 = 0,
		GR9 = 1,
	};
	static const int argreg[6] = { GRdi, GRsi, GRdx, GRcx, GR8, GR9 };
	unsigned long *sp;
	va_list ap;
	int i;

	sp = (unsigned long *)(((uintptr_t)uc->uc_stack.ss_sp + uc->uc_stack.ss_size) & ~(uintptr_t)15);
	*--sp = (unsigned long)__alef_ctx_start;	/* func's return address: entry %rsp is 16n+8, as after a call */
	uc->uc_mcontext.gregs[GRsp] = (long)sp;
	uc->uc_mcontext.gregs[GRip] = (long)func;
	uc->uc_mcontext.gregs[GRbx] = (long)uc->uc_link;
	va_start(ap, argc);
	for(i = 0; i < argc && i < 6; i++)
		uc->uc_mcontext.gregs[argreg[i]] = va_arg(ap, long);
	va_end(ap);
}
