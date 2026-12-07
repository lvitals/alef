/*
 * Microbenchmark: AL (vector-arg count) on a fixed-arity call.
 * SysV only requires AL for variadic callees. If Alef emits
 *   mov $0, %al
 * before every call, this site should show it; GCC typically omits it
 * for a known non-variadic foo.
 *
 * Pair with call_al_variadic.c (printf) before changing docall.
 *
 *   build/alefc-bootstrap -6 -o /tmp/call_al_fixed tests/codegen/call_al_fixed.c
 *   objdump -d --no-show-raw-insn /tmp/call_al_fixed | sed -n '/<test>:/,/^$/p'
 */
extern int foo(int, int);

int
test(int a, int b)
{
	return foo(a, b);
}

int
foo(int a, int b)
{
	return a + b;
}

int
main(void)
{
	return test(1, 2);
}
