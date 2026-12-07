/* Bitfield layout and access: sequential fields share a storage unit, a non-bitfield
 * member may start mid-unit, and a 52-bit uintptr_t field must not write past the
 * structure (musl mallocng struct meta). */
typedef unsigned long uintptr_t;
static void ex(long c){ __asm__ __volatile__("syscall"::"a"(60),"D"(c):"rcx","r11","memory"); }
struct A { int a:3; char c; short s; int b:4; int d:5; long l; };
struct M { void *prev, *next; void *mem; volatile int avail, freed; uintptr_t last_idx:5; uintptr_t freeable:1; uintptr_t sizeclass:6; uintptr_t maplen:8*sizeof(uintptr_t)-12; };
struct W { struct M m; unsigned long guard; };
int main(void){ int rc = 0;
	struct A x; unsigned char *b = (unsigned char *)&x; for (int i = 0; i < (int)sizeof x; i++) b[i] = 0;
	x.a = 3; x.c = 9; x.s = 0x1234; x.b = 5; x.d = 9; x.l = -1;
	if (x.a != 3) ex(11); if (x.c != 9) ex(12); if (x.s != 0x1234) ex(13); if (x.b != 5) ex(14); if (x.d != 9) ex(15); if (x.l != -1) ex(16);
	if (b[1] != 9) ex(2);                    /* c follows the 3 bits of a, at byte 1 */
	struct W w; unsigned char *p = (unsigned char *)&w; for (int i = 0; i < (int)sizeof w; i++) p[i] = 0;
	w.guard = 0x1111111111111111UL;
	w.m.last_idx = 31; w.m.freeable = 1; w.m.sizeclass = 40; w.m.maplen = 0x123456789abUL;
	if (w.guard != 0x1111111111111111UL) ex(3);
	if (w.m.last_idx != 31 || w.m.freeable != 1 || w.m.sizeclass != 40 || w.m.maplen != 0x123456789abUL) ex(4);
	return 0;
}
