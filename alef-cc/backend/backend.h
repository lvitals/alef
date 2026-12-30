/*
 * Native code generator interface.  Each implementation under
 * backend/<arch>/ defines one `const Backend` descriptor; the registry in
 * backend.c selects it by the resolved Target's Arch.  No implementation
 * is named in this header.
 *
 * Everything crosses this boundary as IR: functions, storage definitions
 * and, at the end of the unit, a module of unit-wide symbol attributes and
 * aliases.  A backend sees the compilation context (Target, data model and
 * code generation options), never the AST or the frontend's state.
 */
#ifndef ALEF_BACKEND_H
#define ALEF_BACKEND_H

#include "../../target/compilation_context.h"

struct IrFunction;
struct IrGlobal;
struct IrModule;

struct Backend {
	TargetArchId arch;
	int (*irsupports)(const CompilationContext*, const struct IrFunction*);	/* optional */
	void (*irfunc)(const CompilationContext*, const struct IrFunction*);
	void (*irglobal)(const CompilationContext*, const struct IrGlobal*);
	/* objects; nil unless direct_object */
	void (*finish)(const CompilationContext*, const struct IrModule *unit, char*);
	/* assembly text for alef-as */
	void (*print)(const CompilationContext*, const struct IrModule *unit, char*);
	/* optional: basic asm at file scope (`__asm__("...");`), in order */
	void (*toplevelasm)(const CompilationContext*, const char*);
	int inlines;	/* small functions of the unit go inline (ir_inline()) */
};

/* The native backend for `t`; fatal when this build has none. */
const Backend *backend_select(const Target *t);

/* The compiler's error exit, shared with backends. */
void	fatal(char*, ...) __attribute__((noreturn));

/* the line of the unit's own source file (the CompilationContext's
 * source) that an IR line is - IrInst.line and IrFunction.line count the
 * preprocessed text - or 0 when it is in another file */
long	unitline(long, const char*);

#endif
