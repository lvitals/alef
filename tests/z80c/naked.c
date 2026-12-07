/* __attribute__((naked)): no prologue or epilogue - the asm reads its
 * arguments (one word each above the return address) and returns in HL.
 * expect: 0
 * not: 8080
 */
typedef unsigned char u8;
typedef unsigned short u16;

__attribute__((naked)) u8 add8(u8 a, u8 b)
{
	__asm__("ld hl,2\n\tadd hl,sp\n\tld a,(hl)\n\tinc hl\n\tinc hl\n"
		"\tadd a,(hl)\n\tld l,a\n\tld h,0\n\tret");
}

__attribute__((naked)) u16 sub16(u16 a, u16 b)
{
	__asm__("pop bc\n\tpop hl\n\tpop de\n\tpush de\n\tpush hl\n\tpush bc\n"
		"\tor a\n\tsbc hl,de\n\tret");
}

/* a JP table indexed by 3*i stays as written in a naked function too */
__attribute__((naked)) u8 pick(u8 i)
{
	__asm__("ld hl,2\n\tadd hl,sp\n\tld l,(hl)\n\tld h,0\n\tld e,l\n\tld d,h\n"
		"\tadd hl,hl\n\tadd hl,de\n\tld de,table\n\tadd hl,de\n\tjp (hl)\n"
		"table:\n\tjp one\n\tjp two\n"
		"one:\n\tld hl,10\n\tret\n"
		"two:\n\tld hl,20\n\tret");
}

/* `.rept`: the same lines N times */
__attribute__((naked)) u8 plus3(u8 a)
{
	__asm__("ld hl,2\n\tadd hl,sp\n\tld a,(hl)\n"
		".rept 3\n\tinc a\n.endr\n"
		"\tld l,a\n\tld h,0\n\tret");
}

int main(void)
{
	if(add8(3, 4) != 7) return 1;
	if(plus3(4) != 7) return 4;
	if(sub16(1000, 1) != 999) return 2;
	if(pick(0) != 10 || pick(1) != 20) return 3;
	return 0;
}
