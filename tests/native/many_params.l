/* More than 6 NAMED parameters - lcode.c's own real trigger
 * ("mais de 6 parâmetros ainda não suportado"), unrelated to
 * docall()'s own earlier, separate >6-ARGUMENT extension (that one
 * was the CALLING side, for a variadic callee; this is the RECEIVING
 * side, for an ordinary, non-variadic function declared with more
 * than 6 fixed parameters - a real, different gap, deliberately left
 * open earlier this session because nothing real needed it yet).
 *
 * The 7th parameter onward arrives on the CALLER's own stack (docall()
 * already puts it there), not in a register - spillparams() now just
 * points each one's own offset straight at [RBP+16], [RBP+24], ...
 * instead of spilling a register, since that memory is already stable
 * for the whole call.
 *
 * sum9: all `int`, tests the basic mechanism across the register/
 * stack boundary (6 in registers, 3 more from the stack).
 * mix: a `byte` (1-byte) parameter AFTER the boundary, at position 7 -
 * confirms a narrow stack-passed parameter reads back correctly (only
 * the low byte of its own 8-byte stack slot ever gets touched, on
 * both the push and the read side).
 * Expected: (45==45) + (36==36)*2 = 3. */
extern void exit(int);

int
sum9(int a, int b, int c, int d, int e, int f, int g, int h, int i)
{
	return a+b+c+d+e+f+g+h+i;
}

byte
mix(int a, int b, int c, int d, int e, int f, byte g, int h)
{
	return a+b+c+d+e+f+g+h;
}

void main(void)
{
	int r1;
	byte r2;

	r1 = sum9(1,2,3,4,5,6,7,8,9);
	r2 = mix(1,2,3,4,5,6,7,8);

	exit((r1==45) + (r2==36)*2);
}
