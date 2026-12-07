/* `.range = f()`: an aggregate-valued call initialises a whole aggregate member. */
#include <stddef.h>
#include <stdbool.h>
typedef struct { size_t start, end; } Filerange;
typedef struct { int v; } Arg;
typedef struct Reg Register;
typedef struct {
	int count; Register *reg; size_t reg_slot; Filerange range; size_t pos; size_t newpos;
	bool linewise; const Arg *arg; void *context;
} OperatorContext;
typedef struct { void *context; } Op;
typedef struct { Op *op; Arg arg; } Action;
static Filerange empty(void){ Filerange r = {0,0}; return r; }
static size_t number(int *s){ return 7; }
int main(void){
	Action act = {0}; Action *a = &act; int sel = 0; size_t reg_slot = (size_t)-1; Register *reg = NULL; bool linewise = true; size_t pos = 5; int count = 2;
	OperatorContext c = {
		.count = count,
		.pos = pos,
		.newpos = (size_t)-1,
		.range = empty(),
		.reg = reg,
		.reg_slot = reg_slot == (size_t)-1 ? (size_t)number(&sel) : reg_slot,
		.linewise = linewise,
		.arg = &a->arg,
		.context = a->op ? a->op->context : NULL,
	};
	return !(c.reg_slot == 7 && c.count == 2 && c.pos == 5 && c.linewise);
}
