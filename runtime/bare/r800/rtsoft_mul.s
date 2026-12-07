; ASCII R800: 64-bit multiply with MULUW.
; acc = acc * op, the low 64 bits (signed or not): schoolbook over 16-bit
; words, each partial product a[i]*b[j] (i+j < 4) by MULUW HL,BC (DE:HL = HL * BC, a form kept as
; guaranteed) and added
; into the result at word i+j with the carry run to the top; a zero word
; skips its products, so a narrow value costs only its own width. Replaces the
; bit-by-bit runtime/bare/z80/rtsoft_mul.l for this processor.
.text
.globl __z80_ulmul
__z80_ulmul:
	ld hl,__z80_mr
	xor a
	ld b,8
__z80_mz:
	ld (hl),a
	inc hl
	djnz __z80_mz
	ld c,0
__z80_mi:
	ld b,0
__z80_mj:
	ld a,c
	add b
	cp 4
	jpnc __z80_mn
	push bc
	ld hl,__z80_op
	ld a,b
	call __z80_mw
	push de
	ld hl,__z80_acc
	ld a,c
	call __z80_mw
	ex de,hl
	pop de
	ld a,h
	or l
	jpz __z80_mk
	ld a,d
	or e
	jpz __z80_mk
	ld b,d
	ld c,e
	muluw hl,bc
	ld __z80_mp,hl
	ex de,hl
	ld __z80_mph,hl
	pop bc
	push bc
	ld a,c
	add b
	add a
	ld e,a
	ld d,0
	ld hl,__z80_mr
	add hl,de
	ld a,8
	sub e
	ld b,a
	ld de,__z80_mp
	and a
__z80_ma:
	ldade
	adc (hl)
	ld (hl),a
	inc hl
	inc de
	djnz __z80_ma
	pop bc
	inc b
	jp __z80_mj
; a zero word: no partial product
__z80_mk:
	pop bc
	inc b
	jp __z80_mj
__z80_mn:
	inc c
	ld a,c
	cp 4
	jpc __z80_mi
	ld hl,__z80_mr
	ld de,__z80_acc
	ld bc,8
	ldir
	ret

; DE = 16-bit word A of the 8 bytes at HL; keeps BC
__z80_mw:
	add a
	add l
	ld l,a
	ld a,h
	adc 0
	ld h,a
	ld e,(hl)
	inc hl
	ld d,(hl)
	ret

.data
__z80_mr:
	.byte 0,0,0,0,0,0,0,0
; the 32-bit partial product, then zeros: the carry runs to the top
__z80_mp:
	.byte 0,0
__z80_mph:
	.byte 0,0,0,0,0,0
