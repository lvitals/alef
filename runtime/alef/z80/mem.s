; libalef memory primitives, Z80 (and the processors descending from it).
; Replaces mem.c, which the 8080 (no block instructions) keeps.
;
;   void *memmove(void *dst, void *src, size_t n)    returns dst
;   void *memchr(const void *src, int c, size_t n)
;   size_t strlen(const char *s)
.text
.globl memmove
memmove:
	ld hl,6
	add hl,sp
	ld c,(hl)
	inc hl
	ld b,(hl)
	ld hl,2
	add hl,sp
	ld e,(hl)
	inc hl
	ld d,(hl)
	inc hl
	ld a,(hl)
	inc hl
	ld h,(hl)
	ld l,a
	push de
	ld a,b
	or c
	jrz memmove_done
	push hl
	and a
	sbc hl,de
	pop hl
	jrz memmove_done
	jrnc memmove_fwd
	add hl,bc
	dec hl
	ex de,hl
	add hl,bc
	dec hl
	ex de,hl
	lddr
	jr memmove_done
memmove_fwd:
	ldir
memmove_done:
	pop hl
	ret

; CPIR compares A with (HL), advances HL and decrements BC until either
; it finds a match or BC reaches zero.  BC=0 means 65536 iterations to
; the Z80, so the C n==0 case must be handled before executing CPIR.
.globl memchr
memchr:
	ld hl,6
	add hl,sp
	ld c,(hl)
	inc hl
	ld b,(hl)
	ld a,b
	or c
	jrz memchr_not_found
	ld hl,4
	add hl,sp
	ld a,(hl)
	ld hl,2
	add hl,sp
	ld e,(hl)
	inc hl
	ld d,(hl)
	ex de,hl
	cpir
	jrnz memchr_not_found
	dec hl
	ret
memchr_not_found:
	ld hl,0
	ret

; Start BC at 0xffff: every byte including the terminating NUL is one
; CPIR iteration.  HL is then one byte past the NUL, so subtract the
; original pointer and one to obtain the length.
.globl strlen
strlen:
	ld hl,2
	add hl,sp
	ld e,(hl)
	inc hl
	ld d,(hl)
	ex de,hl
	push hl
	xor a
	ld bc,0xffff
	cpir
	pop de
	and a
	sbc hl,de
	dec hl
	ret
