/*
 * Z80 soft runtime: the unsigned 64-bit division's entry, acc = acc /
 * op with the remainder in tmp: bit by bit (__z80_uldivbits,
 * rtsoft_long.l). The Z280 replaces this member with its own
 * runtime/bare/z280/rtsoft_udiv.s (DIVUW when the divisor fits 16 bits).
 */
void __z80_uldivbits(void);

void
__z80_uldiv(void)
{
	__z80_uldivbits();
}
