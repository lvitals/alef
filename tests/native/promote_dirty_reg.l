/* A real bug found by testing, not inspection: OCONV's old code
 * treated every widening conversion (`byte`/`short` promoted to
 * `int`/`long` - real C's own usual arithmetic conversions) as if it
 * were amd64's free 32->64 zero-extend (a real architectural
 * guarantee, but ONLY for an actual 32-bit register WRITE clearing
 * its own register's upper 32 bits) - an 8/16-bit register write does
 * NOT do the analogous thing (`mov al, ...` leaves the rest of EAX
 * untouched, a genuinely different x86-64 rule). Silently wrong only
 * once the destination register already holds something in its own
 * upper bits from EARLIER in the same function - passes by accident
 * when a scratch register happens to start clean (most of this
 * session's own earlier byte/short tests, without meaning to, always
 * ran with clean registers), fails for real once it doesn't.
 *
 * `junk` deliberately dirties scratch[0] with a value whose own upper
 * 16 bits are non-zero BEFORE `a`/`b` (byte and short) ever get
 * promoted to `int` for arithmetic - if the promotion is still
 * silently skipped, the promoted value keeps `junk`'s own leftover
 * high bits instead of `a`/`b`'s real, sign/zero-extended one, and
 * the comparisons below come out false.
 *
 * Expected: (300==300)*1 + (1==1)*2 = 3. */
extern void exit(int);

void main(void)
{
	byte a, b;
	short c, d;
	int junk, r1, r2;

	junk = 0x7fffff00;
	a = 200;
	junk = junk + 1;
	b = 100;
	r1 = (a + b == 300);

	junk = 0x7fffff00;
	c = 30000;
	junk = junk + 1;
	d = -29999;
	r2 = (c + d == 1);

	exit(r1 + r2*2);
}
