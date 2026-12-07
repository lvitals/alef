/* Compound-assignment operators (`+=`/`-=`/`*=`/`/=`) on a `double`
 * lvalue - docompoundarith()/docompounddiv() (native.c) used to run
 * UNCONDITIONALLY with plain GP integer instructions (AADD/ASUB/
 * AIMUL/IDIV) regardless of the lvalue's real type - for a float
 * operand, that reinterprets the double's own 8-byte IEEE754 bit
 * pattern as a two's-complement integer and adds/subtracts/
 * multiplies/divides THAT raw bit pattern, instead of running a real
 * ADDSD/SUBSD/MULSD/DIVSD.
 *
 * Found via unmodified Lua 5.4's own lvm.c: `luaV_flttointeger()`'s
 * `f += 1;` (converting a floor()'d double to its ceiling by adding a
 * literal 1.0, needed for e.g. `for i=9,3.4,-1`) computed the INTEGER
 * sum of 3.0's own bit pattern (0x4008000000000000) and 1.0's own bit
 * pattern (0x3FF0000000000000) - 0x7FF8000000000000, which happens to
 * be the bit pattern for a real IEEE754 NaN - silently corrupting
 * every real `for` loop whose float limit needed rounding UP to
 * become a valid integer bound (the loop simply never ran at all,
 * since a NaN limit fails every comparison).
 *
 * Expected: exit(0) - all four operators give the real, correct
 * floating-point result. */
extern void exit(int);

void main(void)
{
	double f;

	f = 3.0;
	f += 1;
	if(f != 4.0)
		exit(1);

	f = 10.0;
	f -= 2.5;
	if(f != 7.5)
		exit(2);

	f = 3.0;
	f *= 2.0;
	if(f != 6.0)
		exit(3);

	f = 10.0;
	f /= 4.0;
	if(f != 2.5)
		exit(4);

	exit(0);
}
