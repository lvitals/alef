/* `__asm` at the end of its line opens a block of assembly text up to
 * `__endasm;` (basic asm, after the preprocessor: macros expanded,
 * comments gone); `__asm (...)` stays GNU asm. */
#include <stdio.h>

#define NOP nop

int main(void)
{
	int n = 1;

	__asm
		NOP	// a macro
		nop
	__endasm;
	__asm ("nop");
	__asm
		nop
	__endasm
	n++;
	if (n != 2) {
		printf("n=%d\n", n);
		return 1;
	}
	printf("ok\n");
	return 0;
}
