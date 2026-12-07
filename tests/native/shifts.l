/* `<<`/`>>` (OLSH/ORSH, straight from the parser) AND tree.c's own
 * strength-reduction of a constant power-of-2 `*`/`/` into a shift
 * (OALSH/OARSH - a completely different front-end node for the exact
 * same instruction) - both must reach the SAME ASHL/ASHR/ASAR
 * encoding in native.c/asm6.c. Also confirms right shift picks
 * ASHR (logical) for an unsigned left operand and ASAR (arithmetic,
 * sign-preserving) for a signed one - a real choice with no single
 * "correct" answer C itself makes.
 *
 *   3 << 2 == 12                (explicit OLSH)
 *   -8 >> 2 == -2                (explicit ORSH, signed -> ASAR)
 *   0xf0000000u >> 4 == 0x0f000000  (explicit ORSH, unsigned -> ASHR)
 *   5 * 2 == 10                  (OMUL -> OALSH strength reduction)
 *   -16 / 4 == -4                (ODIV -> OARSH strength reduction)
 *
 * Expected: all five true, exit 31 (1+2+4+8+16). */
extern void exit(int);

void main(void)
{
	int a, b, r1, r2, r4, r5;
	unsigned int u, r3;

	a = 3;
	b = 2;
	r1 = a << b;
	r2 = -8 >> 2;
	u = 0xf0000000;
	r3 = u >> 4;
	a = 5;
	r4 = a * 2;
	r5 = -16 / 4;
	exit((r1==12) + (r2==-2)*2 + (r3==0x0f000000)*4 + (r4==10)*8 + (r5==-4)*16);
}
