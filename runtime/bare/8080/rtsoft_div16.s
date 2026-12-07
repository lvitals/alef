; Soft runtime, Intel 8080 and every processor descending from it: the
; 16-bit division, for the processors without a divide instruction.
;
;   __z80_udiv16   HL = HL / DE, DE = HL % DE, unsigned
;   __z80_sdiv16   the same, signed: the quotient truncated toward zero,
;                  the remainder with the dividend's sign
;
; Restoring division, one quotient bit per step: the dividend shifts
; out of HL as the quotient shifts in; DE is the partial remainder, BC
; the divisor. A divisor of zero gives a quotient of 0xFFFF and the
; dividend as the remainder.
.text
.globl __z80_udiv16
__z80_udiv16:
	ld b,d
	ld c,e
	ld de,0
	ld a,16
__z80_div16_step:
	push af
	add hl,hl
	ld a,e
	rla
	ld e,a
	ld a,d
	rla
	ld d,a
	; a 17th remainder bit: it is above the divisor
	jpc __z80_div16_take
	ld a,e
	sub c
	ld a,d
	sbc b
	jpc __z80_div16_next
__z80_div16_take:
	ld a,e
	sub c
	ld e,a
	ld a,d
	sbc b
	ld d,a
	inc l
__z80_div16_next:
	pop af
	dec a
	jpnz __z80_div16_step
	ret

.globl __z80_sdiv16
__z80_sdiv16:
	ld a,h
	xor d
	push af
	ld a,h
	push af
	or a
	jpp __z80_div16_hlpos
	call __z80_div16_neghl
__z80_div16_hlpos:
	ld a,d
	or a
	jpp __z80_div16_depos
	ex de,hl
	call __z80_div16_neghl
	ex de,hl
__z80_div16_depos:
	call __z80_udiv16
	pop af
	or a
	jpp __z80_div16_rempos
	ex de,hl
	call __z80_div16_neghl
	ex de,hl
__z80_div16_rempos:
	pop af
	or a
	retp
	; fall into the negation of the quotient
__z80_div16_neghl:
	ld a,l
	cpl
	ld l,a
	ld a,h
	cpl
	ld h,a
	inc hl
	ret
