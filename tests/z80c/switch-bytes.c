/* switch on a zero-extended byte (a case past 255 never taken), on an
 * int whose cases share their high byte, and on one whose don't; byte
 * compares and shifts of bytes in loops
 * expect: 0
 */
typedef unsigned char u8;

static int
onbyte(u8 v)
{
	switch(v) {
	case 0: return 10;
	case 7: return 11;
	case 255: return 12;
	case 256: return 13;
	}
	return 14;
}

static int
samehigh(int v)
{
	switch(v) {
	case 0x301: return 1;
	case 0x302: return 2;
	case 0x3ff: return 3;
	}
	return 4;
}

static int
lowhigh(int v)
{
	switch(v) {
	case 1: return 1;
	case 2: return 2;
	}
	return 3;
}

static int
mixed(int v)
{
	switch(v) {
	case 5: return 1;
	case 0x105: return 2;
	case -1: return 3;
	}
	return 4;
}

static int
loop(u8 n, u8 *p)
{
	int s = 0;
	u8 j;

	for(j = 0; j < n; j++)
		s += (p[j] >> 6) + (p[j] >> 3) * 10 + (p[j] >> 1) * 100;
	return s;
}

int
main(void)
{
	static u8 bytes[] = { 0xff, 0x40, 0x07, 0x80 };

	if(onbyte(0) != 10 || onbyte(7) != 11 || onbyte(255) != 12 || onbyte(1) != 14)
		return 1;
	if(samehigh(0x301) != 1 || samehigh(0x302) != 2 || samehigh(0x3ff) != 3 ||
	   samehigh(0x401) != 4 || samehigh(0x201) != 4 || samehigh(1) != 4)
		return 2;
	if(lowhigh(1) != 1 || lowhigh(2) != 2 || lowhigh(0x101) != 3 || lowhigh(-255) != 3)
		return 3;
	if(mixed(5) != 1 || mixed(0x105) != 2 || mixed(-1) != 3 || mixed(0x205) != 4 || mixed(0xff) != 4)
		return 4;
	if(loop(4, bytes) != (3 + 31*10 + 127*100) + (1 + 8*10 + 32*100) +
	   (0 + 0 + 3*100) + (2 + 16*10 + 64*100))
		return 5;
	return 0;
}
