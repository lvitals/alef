; 8080 soft runtime: 64-bit integer add, subtract, negate
; and complement on __z80_acc/__z80_op (rtsoft_ladd.l, in assembly).
.text
.globl __z80_ladd
__z80_ladd:
	ld hl,__z80_acc
	ld de,__z80_op
	ld b,8
	and a
__z80_ladd1:
	ldade
	adc (hl)
	ld (hl),a
	inc hl
	inc de
	dec b
	jpnz __z80_ladd1
	ret

.globl __z80_lsub
__z80_lsub:
	ld hl,__z80_acc
	ld de,__z80_op
	ld b,8
	and a
__z80_lsub1:
	ldade
	ld c,a
	ld a,(hl)
	sbc c
	ld (hl),a
	inc hl
	inc de
	dec b
	jpnz __z80_lsub1
	ret

.globl __z80_lnot
__z80_lnot:
	ld hl,__z80_acc
	ld b,8
__z80_lnot1:
	ld a,(hl)
	cpl
	ld (hl),a
	inc hl
	dec b
	jpnz __z80_lnot1
	ret

; acc = 0 - acc
.globl __z80_lneg
__z80_lneg:
	ld hl,__z80_acc
	ld b,8
	and a
__z80_lneg1:
	ld a,0
	sbc (hl)
	ld (hl),a
	inc hl
	dec b
	jpnz __z80_lneg1
	ret
