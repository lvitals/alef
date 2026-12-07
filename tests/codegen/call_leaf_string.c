/*
 * Microbenchmark: string-literal argument via directargs.
 * Ideal: mov $str,%rdi; call sink — no push/pop shuffle.
 *
 *   build/alefc -6 -o /tmp/call_leaf_string tests/codegen/call_leaf_string.c
 *   objdump -d --no-show-raw-insn /tmp/call_leaf_string | sed -n '/<test>:/,/^$/p'
 */
extern int sink(const char *);

int
test(void)
{
	return sink("x");
}

int
main(void)
{
	return test();
}
