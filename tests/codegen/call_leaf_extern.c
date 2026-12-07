/*
 * Regression: External FILE*-like global must load the pointer value,
 * not pass &sym (Dconst). Broke close_file(__stdin_used) in stdio_exit
 * after directargs expansion.
 *
 *   build/alefc-bootstrap -6 -o /tmp/call_leaf_extern tests/codegen/call_leaf_extern.c
 *   objdump -d --no-show-raw-insn /tmp/call_leaf_extern | sed -n '/<test>:/,/^$/p'
 * Ideal: mov abs,%rdi (memory load), never mov $abs,%rdi.
 */
typedef struct F {
	char pad[8];
} F;

extern F *volatile gp;

void sink(F *);

void
test(void)
{
	sink(gp);
}

F obj;
F *volatile gp = &obj;

void
sink(F *f)
{
	(void)f;
}

int
main(void)
{
	test();
	return 0;
}
