/* expect: 63 */
/* C99 6.4.4.1 literal types under int 16 / long 32 / long long 64. */
int
main(void)
{
	return (sizeof(40000) == 4) +		/* decimal: int, long */
		2 * (sizeof(0xffff) == 2) +	/* hex: unsigned int */
		4 * (sizeof(0x10000) == 4) +	/* hex: long */
		8 * (sizeof(3000000000) == 8) +	/* decimal: long long */
		16 * (sizeof(3000000000u) == 4) +	/* unsigned long */
		32 * (sizeof(1ll) == 8);
}
