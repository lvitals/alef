/* .data copied from ROM, .rodata left in ROM, .bss cleared:
 * built with -nostartfiles and machines/z80-romload.mem; exit 134. */
unsigned char g = 5;
const unsigned char k[4] = {9,8,7,6};
const char *const msg = "ok";
unsigned short tab[3] = {1,2,3};
unsigned char z;
static unsigned char big[100];
int main(void)
{
	int i, s = 0;
	for(i = 0; i < 100; i++) s += big[i];
	if(s != 0) return 1;
	tab[2] += 10;
	z = g + tab[1] + k[2] + tab[2] + msg[1];
	return z;
}
