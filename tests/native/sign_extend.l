/* Widening a genuinely negative SIGNED value (`(lint)x` where x=-5)
 * needs real sign extension, not the free zero-extend a real
 * amd64 32-bit register write gives an unsigned/pointer source
 * (conv.l already covers that case) - gen_expr()'s OCONV case now
 * emits AMOVSXD (the real 32->64 sign-extend opcode) instead of
 * fatal()ing. Verified at the encoder level too (test_six.c) that
 * -1 sign-extends to a real 64-bit -1, not 0x00000000ffffffff.
 * Expected: 1 (y == -5). */
extern void exit(int);

void main(void)
{
	int x;
	lint y;

	x = 0 - 5;
	y = (lint)x;
	exit(y == -5 ? 1 : 0);
}
