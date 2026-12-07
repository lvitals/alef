/* Real byte-typed (1-byte) code, end to end: a global `byte`, written
 * through a function PARAMETER (native.c's own argregs[] includes
 * RDI/RSI - the exact registers whose byte form needs a REX prefix
 * to mean SIL/DIL instead of the legacy AH/CH/DH/BH high-byte
 * aliases, asm6.c's own encregreg()/encmem() note), then read back
 * into a local `byte`. Verified at the raw encoding level already
 * (tests/unit/test_six.c) that REX is genuinely present, not
 * just that this happens to work by accident. Expected: 66. */
extern void exit(int);

byte g;

void set(byte v)
{
	g = v;
}

void main(void)
{
	byte x;

	set(66);
	x = g;
	exit(x);
}
