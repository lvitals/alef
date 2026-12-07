/*
 * Microbenchmark: global value and &global as call arguments.
 * Ideal: mov g,%edi / mov $g,%rsi straight into argregs — no push/pop.
 *
 *   build/alefc -6 -o /tmp/call_leaf_global tests/codegen/call_leaf_global.c
 *   objdump -d --no-show-raw-insn /tmp/call_leaf_global | sed -n '/<test>:/,/^$/p'
 */
int g = 42;

extern int sink(int, int *);

int
test(void)
{
	return sink(g, &g);
}

int
main(void)
{
	return test();
}
