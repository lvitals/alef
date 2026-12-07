/* setjmp returns the longjmp value (and 1 for longjmp(j, 0)). alef-as
 * encoded musl longjmp's `adc %esi,%eax` with swapped operands, so
 * setjmp always returned 0 again and the program looped forever. */
#include <stdio.h>
#include <setjmp.h>

static jmp_buf j;
static int depth;

static void jump(int v)
{
	depth++;
	longjmp(j, v);
}

int main(void)
{
	volatile int round = 0;
	int r = setjmp(j);

	if (round == 0) {
		round = 1;
		jump(7);
	}
	if (round == 1) {
		if (r != 7) { printf("r=%d want 7\n", r); return 1; }
		round = 2;
		jump(0);
	}
	if (r != 1 || depth != 2) { printf("r=%d depth=%d\n", r, depth); return 1; }
	printf("ok\n");
	return 0;
}
