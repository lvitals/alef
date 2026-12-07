/* Native backend registry: the only place that knows which backend/<arch>/
 * implementations this build of alef-cc contains. */
#include <u.h>
#include <libc.h>
#include "backend.h"

#ifdef ALEF_ARCH_AMD64
extern const Backend amd64_backend;
#endif
/* the Z80 family: a backend per processor (backend/8080/zsel.h) */
#ifdef ALEF_ARCH_I8080
extern const Backend i8080_backend;
#endif
#ifdef ALEF_ARCH_Z80
extern const Backend z80_backend;
#endif
#ifdef ALEF_ARCH_Z180
extern const Backend z180_backend;
#endif
#ifdef ALEF_ARCH_EZ80
extern const Backend ez80_backend;
#endif
#ifdef ALEF_ARCH_R800
extern const Backend r800_backend;
#endif
#ifdef ALEF_ARCH_Z280
extern const Backend z280_backend;
#endif
#ifdef ALEF_ARCH_RISCV64
extern const Backend riscv64_backend;
#endif

static const Backend *const backends[] = {
#ifdef ALEF_ARCH_AMD64
	&amd64_backend,
#endif
#ifdef ALEF_ARCH_I8080
	&i8080_backend,
#endif
#ifdef ALEF_ARCH_Z80
	&z80_backend,
#endif
#ifdef ALEF_ARCH_Z180
	&z180_backend,
#endif
#ifdef ALEF_ARCH_EZ80
	&ez80_backend,
#endif
#ifdef ALEF_ARCH_R800
	&r800_backend,
#endif
#ifdef ALEF_ARCH_Z280
	&z280_backend,
#endif
#ifdef ALEF_ARCH_RISCV64
	&riscv64_backend,
#endif
	nil
};

const Backend *
backend_select(const Target *t)
{
	const BackendInfo *info;
	const Backend *b;
	int i;

	info = backend_info(t->arch->id);
	for(i = 0; (b = backends[i]) != nil; i++) {
		if(b->arch != t->arch->id)
			continue;
		/* The driver plans object vs. assembly output from BackendInfo. */
		if(info == nil || (b->finish != nil) != (info->direct_object != 0))
			fatal("native backend: '%s' disagrees with its BackendInfo",
				t->arch->name);
		return b;
	}
	fatal("native backend: target '%s' (%s) has no implementation in this alef-cc",
		t->name, t->arch->name);
	return nil;
}
