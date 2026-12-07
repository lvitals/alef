/* A real cast used as a value (`(lint)x`, 4->8 bytes, unsigned
 * source) - gen_stmt()'s own OCONV case already covered one used as a
 * bare statement (`(void)x;`); this is the different, more common
 * shape (the result is actually used). amd64 already zero-extends a
 * 32-bit register write into its own 64-bit register for free
 * (architectural, not this port's doing) - gen_expr()'s own OCONV
 * case relies on exactly that for an unsigned/pointer source, and
 * still fatal()s for a signed one (would need a real MOVSX, not in
 * this encoder). Expected: 5. */
extern void exit(int);

void main(void)
{
	uint x;
	lint y;

	x = 5;
	y = (lint)x;
	exit(y);
}
