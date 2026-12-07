/*
 * Microbenchmark: SysV two-arg call.
 * Ideal amd64 shape (~):
 *   mov %edi,%edi / keep a,b in edi/esi; call foo; ret
 * Alef today tends to evaluate into %rax then:
 *   push %rax; pop %rdi; push ...; pop %rsi; xor %al,%al; call
 *
 * Build:
 *   build/alefc -6 -c tests/codegen/call_simple.c -o /tmp/call_simple.o
 *   objdump -d --no-show-raw-insn /tmp/call_simple.o
 */
extern int foo(int, int);

int
test(int a, int b)
{
	return foo(a, b);
}

int
main(void)
{
	return test(1, 2);
}
