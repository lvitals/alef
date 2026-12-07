/* GNU basic asm at file scope: a whole function written in asm, called
 * from C (its argument one word above the return address, result in HL).
 * expect: 0
 */
__asm__(".globl triple\ntriple:\n\tld hl,2\n\tadd hl,sp\n\tld a,(hl)\n\tld l,a\n\tadd a,l\n\tadd a,l\n\tld l,a\n\tld h,0\n\tret");
unsigned char triple(unsigned char);
int main(void) { return triple(5) == 15 ? 0 : 1; }
