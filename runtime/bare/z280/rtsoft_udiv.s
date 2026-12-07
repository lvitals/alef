; Zilog Z280: the unsigned 64-bit division's entry, acc = acc / op with
; the remainder in tmp. A divisor that fits 16 bits (x / 10, x % 1000)
; takes four DIVUW DEHL,BC steps over the dividend's 16-bit words from
; the top - each step's remainder is below the divisor, so its quotient
; fits 16 bits; any other divisor (and zero) goes bit by bit
; (__z80_uldivbits). Replaces runtime/bare/z80/rtsoft_udiv.l.
.text
.globl __z80_uldiv
__z80_uldiv:
	ld hl,__z80_op
	inc hl
	inc hl
	ld b,6
	xor a
__z80_dz:
	or (hl)
	inc hl
	djnz __z80_dz
	jpnz __z80_uldivbits
	ld hl,(__z80_op)
	ld a,h
	or l
	jpz __z80_uldivbits
	ld b,h
	ld c,l
	ld hl,__z80_acc
	ld de,6
	add hl,de
	ld __z80_dp,hl
	ld de,0
	ld a,4
__z80_dl:
	push af
	ld hl,(__z80_dp)
	push de
	ld e,(hl)
	inc hl
	ld d,(hl)
	ex de,hl
	pop de
	divuw dehl,bc
	push de
	ex de,hl
	ld hl,(__z80_dp)
	ld (hl),e
	inc hl
	ld (hl),d
	dec hl
	dec hl
	dec hl
	ld __z80_dp,hl
	pop de
	pop af
	dec a
	jpnz __z80_dl
	ex de,hl
	ld __z80_tmp,hl
	ld hl,__z80_tmp
	inc hl
	inc hl
	xor a
	ld b,6
__z80_dt:
	ld (hl),a
	inc hl
	djnz __z80_dt
	ret

.data
__z80_dp:
	.byte 0,0
