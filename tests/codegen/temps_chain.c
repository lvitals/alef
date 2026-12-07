/*
 * Microbenchmark: simple SSA chain — no calls.
 * Ideal: keep x/y/z in registers (or reuse one), minimal stack traffic.
 * Bad: every temporary spilled to [rbp] and reloaded.
 *
 * Build (bootstrap until selfhost malloc/six_encode is fixed):
 *   build/alefc-bootstrap -6 -o /tmp/temps_chain tests/codegen/temps_chain.c
 *   objdump -d --no-show-raw-insn /tmp/temps_chain | sed -n '/<f>:/,/^$/p'
 */
int
f(int a, int b)
{
	int x = a + b;
	int y = x * 3;
	int z = y - a;
	return z + b;
}

int
main(void)
{
	return f(10, 7);
}
