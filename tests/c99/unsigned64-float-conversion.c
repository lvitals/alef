/* unsigned 64-bit <-> double / float / long double conversions */
volatile unsigned long big = 0x8000000000000001UL;
volatile unsigned long max = 0xFFFFFFFFFFFFF800UL;
volatile unsigned long small = 12345;
volatile double db = 9223372036854775809.0;
volatile double dsmall = 12345.0;
volatile long double ld = 9223372036854775809.0L;
volatile float fl = 9223372036854775808.0f;

int main(void)
{
	if((double)big != 9223372036854775808.0) return 1;
	if((double)small != 12345.0) return 2;
	if((float)big != 9223372036854775808.0f) return 3;
	if((long double)big != 9223372036854775809.0L) return 4;
	if((unsigned long)db != 9223372036854775808UL) return 5;
	if((unsigned long)dsmall != 12345UL) return 6;
	if((unsigned long)fl != 9223372036854775808UL) return 7;
	if((unsigned long)ld != 9223372036854775809UL) return 8;
	if((unsigned long)(double)max != max) return 9;
	return 0;
}
