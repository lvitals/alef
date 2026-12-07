/* `__asm ... __endasm;`: a block of assembly text after the preprocessor
 * (macros expanded, comments gone), at file scope and in a naked
 * function, next to GNU __asm__.
 * expect: 0
 * not: 8080
 */
typedef unsigned char u8;

#define BASE 40

u8 two(void);

__asm
	.text
two:
	ld hl,2		// a constant
	ret
__endasm;

__attribute__((naked)) u8 add(u8 a)
{
	__asm
	ld hl,2
	add hl,sp
	ld a,(hl)
	add a,BASE
	ld l,a
	ld h,0
	ret
	__endasm;
}

int main(void)
{
	if(two() != 2) return 1;
	if(add(2) != 42) return 2;
	return 0;
}
