/* GNU extended asm with what the 8080 has too: the 8-bit registers,
 * the pairs, memory through HL and constants.
 * expect: 0
 */
typedef unsigned char u8;
typedef unsigned short u16;

static u8 add8(u8 x, u8 y)
{
	u8 r;
	__asm__("ld a,%1\n\tadd a,%2\n\tld %0,a" : "=r"(r) : "r"(x), "r"(y) : "a");
	return r;
}

static u16 add16(u16 x, u16 y)
{
	u16 r;
	__asm__("add hl,de" : "=h"(r) : "0"(x), "d"(y));
	return r;
}

static u16 swap(u16 v)
{
	__asm__("ld a,%L0\n\tld %L0,%H0\n\tld %H0,a" : "+r"(v) : : "a");
	return v;
}

static u8 bump(u8 *p)
{
	__asm__("inc %0" : "+m"(*p));
	return *p;
}

static u8 hilo(u8 x, u8 y)
{
	u8 r;
	__asm__("ld a,%1\n\tsub %2\n\tld %0,a" : "=l"(r) : "b"(x), "c"(y) : "a");
	return r;
}

int main(void)
{
	u8 b = 7;

	if(add8(3, 4) != 7) return 1;
	if(add16(1000, 234) != 1234) return 2;
	if(swap(0x1234) != 0x3412) return 3;
	if(bump(&b) != 8 || b != 8) return 4;
	if(hilo(50, 8) != 42) return 5;
	__asm__ volatile("nop");
	return 0;
}
