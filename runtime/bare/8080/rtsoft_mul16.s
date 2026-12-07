; Soft runtime, Intel 8080 and every processor descending from it: the
; 16-bit multiplication, for the processors without a multiply
; instruction.
;
;   __z80_mul16    HL = HL * DE (the low word: signed or not, the same);
;                  A, BC and DE are lost
;
; Shift and add, the multiplier's bits from the top.
.text
.globl __z80_mul16
__z80_mul16:
	ld b,h
	ld c,l
	ld hl,0
	ld a,16
__z80_mul16_bit:
	add hl,hl
	ex de,hl
	add hl,hl
	ex de,hl
	jpnc __z80_mul16_next
	add hl,bc
__z80_mul16_next:
	dec a
	jpnz __z80_mul16_bit
	ret
