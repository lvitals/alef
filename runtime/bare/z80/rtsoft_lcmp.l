/*
 * Z80 soft runtime: 64-bit integer comparison, acc against op: -1, 0 or
 * 1 (the code generator reads it the way it reads __z80_dcmp's).
 */
#include "rtsoft_bits.h"

/* unsigned */
int
__z80_lcmp(void)
{
	u8 *a, *b;
	int i;

	a = __z80_accbyte(7);
	b = __z80_opbyte(7);
	for(i = 0; i < 8; i = i + 1){
		if(*a != *b){
			if(*a < *b)
				return -1;
			return 1;
		}
		a = a - 1;
		b = b - 1;
	}
	return 0;
}

/* signed: a sign the other lacks decides */
int
__z80_lscmp(void)
{
	u8 *a, *b;

	a = __z80_accbyte(7);
	b = __z80_opbyte(7);
	if((*a ^ *b) & 0x80){
		if(*a & 0x80)
			return -1;
		return 1;
	}
	return __z80_lcmp();
}
