/* GNU extended asm on the Z80 family: register constraints by width,
 * matching and read-write operands, %L/%H, memory and constant
 * operands, an IX clobber with IX the frame pointer, %= labels.
 * expect: 0
 * not: 8080
 */
typedef unsigned char u8;
typedef unsigned short u16;

static u8 g = 5;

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

static u8 viaix(u8 v)
{
	u8 r;
	__asm__("push %1\n\tpop ix\n\tld a,(ix+1)\n\tld %0,a" : "=a"(r) : "r"(&g - 1) : "ix");
	(void)v;
	return r;
}

static u8 mem(u8 *p)
{
	u8 r;
	__asm__("ld a,%1\n\tinc a\n\tld %0,a" : "=b"(r) : "m"(*p) : "a");
	return r;
}

static u8 imm(void)
{
	u8 r;
	__asm__("ld %0,%1" : "=e"(r) : "i"(42));
	return r;
}

/* a table of JPs indexed by 3*i: its jumps must keep their 3 bytes */
static u8 pick(u8 i)
{
	u8 r;
	__asm__("ld l,%1\n\tld h,0\n\tld e,l\n\tld d,h\n\tadd hl,hl\n\tadd hl,de\n"
		"\tld de,tab%=\n\tadd hl,de\n\tjp (hl)\n"
		"tab%=:\n\tjp one%=\n\tjp two%=\n\tjp three%=\n"
		"one%=:\n\tld a,10\n\tjr done%=\n"
		"two%=:\n\tld a,20\n\tjr done%=\n"
		"three%=:\n\tld a,30\n"
		"done%=:\n\tld %0,a"
		: "=r"(r) : "r"(i) : "a", "de", "hl");
	return r;
}

int main(void)
{
	u8 b = 7;
	u16 w;
	int lbl = 0;

	if(add8(3, 4) != 7) return 1;
	if(add16(1000, 234) != 1234) return 2;
	if(swap(0x1234) != 0x3412) return 3;
	if(viaix(0) != 5) return 4;
	if(mem(&b) != 8) return 5;
	if(imm() != 42) return 6;
	__asm__ volatile("nop");
	w = 0;
	__asm__("ld de,%1\nloop%=:\n\tinc hl\n\tdec de\n\tld a,d\n\tor e\n\tjr nz,loop%=\n" : "=h"(w) : "i"(3), "0"(w) : "a", "de");
	(void)lbl;
	if(w != 3) return 7;
	if(pick(0) != 10 || pick(1) != 20 || pick(2) != 30) return 8;
	return 0;
}
