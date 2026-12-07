/* GNU labels as values: `&&label` and `goto *p` (a static dispatch table
 * in an interpreter loop, labels taken after the goto, `?:` of label
 * addresses). Lowered to numbered labels + a switch (decl.c). */
#include <stdio.h>
enum { PUSH, ADD, MUL, PRINT, HALT };
static int run(const int *code)
{
	static void *dispatch[] = { &&op_push, &&op_add, &&op_mul, &&op_print, &&op_halt };
	int stack[16], sp = 0, pc = 0, out = 0;
#define NEXT goto *dispatch[code[pc++]]
	NEXT;
op_push:  stack[sp++] = code[pc++]; NEXT;
op_add:   sp--; stack[sp-1] += stack[sp]; NEXT;
op_mul:   sp--; stack[sp-1] *= stack[sp]; NEXT;
op_print: out = stack[sp-1]; NEXT;
op_halt:  return out;
}
static int later(int k)
{
	void *p = k ? &&two : &&one;	/* labels taken, jumped to later */
	goto *p;
one:	return 1;
two:	return 2;
}
int main(void)
{
	static const int prog[] = { PUSH, 6, PUSH, 7, MUL, PUSH, 3, ADD, PRINT, HALT };
	int r = run(prog), a = later(0), b = later(1);
	printf("%d %d %d\n", r, a, b);
	return !(r == 45 && a == 1 && b == 2);
}
