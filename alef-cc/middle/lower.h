/*
 * AST -> Alef IR lowering.  The only middle-end file that sees the AST;
 * it reads typed, rewritten function bodies (fungen()'s semantic end) and
 * never modifies them.  A construct outside the lowered subset fails the
 * whole function, with the reason recorded (lower_why()).
 */
#include "ir.h"

/*
 * Lower one function definition into a module of its own: the function,
 * its `par` arms and proc/task thunks, and declarations of what they
 * reference.  Verified; nil when the function cannot be lowered.  With
 * `dump`, the IR (or the reason) goes to stdout, as `-d R` asks.  The
 * caller frees the module.
 */
IrModule *lower_function(const CompilationContext *context, Node *name, Node *body,
	int dump);
/* Lower one storage definition, including bytes and symbolic relocations. */
IrModule *lower_global_data(const CompilationContext *context, Node *name);
/* The string literals made since the last call, as local read-only
 * definitions in creation order; nil when there are none. */
IrModule *lower_strings(const CompilationContext *context);
/* The unit's symbol attributes and aliases, once the unit is read. */
IrModule *lower_unit(const CompilationContext *context);
/* Why the last lower_function() returned nil. */
const char *lower_why(void);
/* End of a compilation unit: `-d R` totals, and the per-unit state reset. */
void lower_finish(void);
