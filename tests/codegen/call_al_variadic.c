/*
 * Microbenchmark: AL on a true variadic call (printf).
 * Expect mov $N, %al (N = XMM args used; here 0) before call — required by SysV.
 *
 *   build/alefc-bootstrap -6 -o /tmp/call_al_var tests/codegen/call_al_variadic.c
 *   objdump -d --no-show-raw-insn /tmp/call_al_var | sed -n '/<test>:/,/^$/p'
 */
int printf(const char *, ...);

int
test(int a, int b)
{
	return printf("%d %d\n", a, b);
}

int
main(void)
{
	return test(1, 2) < 0;
}
