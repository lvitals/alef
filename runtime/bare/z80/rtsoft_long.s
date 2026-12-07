; Z80 (and its descendants) soft runtime: 64-bit integer division on
; __z80_acc/__z80_op (rtsoft_long.l, in assembly).
;
;   __z80_uldivbits  acc = acc / op, tmp = acc % op, unsigned; a divisor of
;                    zero gives 0 and 0 (__z80_uldiv calls it, or a
;                    processor's own division where the divisor does not
;                    suit the hardware)
;   __z80_ulmod      acc = acc % op, unsigned
;   __z80_ldiv       acc = acc / op, signed, truncated toward zero
;   __z80_lmod       acc = acc % op, signed: the sign of the dividend
;
; Restoring division, one quotient bit per step, from the dividend's top
; non-zero byte: a 32-bit long (or a 16-bit int) widened to 64 bits costs
; its own width.  The dividend shifts out of acc as the quotient shifts in;
; tmp is the partial remainder.  AF, BC, DE and HL change.
.text
.globl __z80_uldivbits
__z80_uldivbits:
	; tmp = 0
	ld hl,__z80_tmp
	ld b,8
__z80_ud_clr:
	ld (hl),0
	inc hl
	djnz __z80_ud_clr
	; a zero divisor: quotient 0
	ld hl,__z80_op
	ld b,8
	xor a
__z80_ud_zero:
	or (hl)
	inc hl
	djnz __z80_ud_zero
	jr nz,__z80_ud_top
	ld hl,__z80_acc
	ld b,8
__z80_ud_clracc:
	ld (hl),0
	inc hl
	djnz __z80_ud_clracc
	ret
	; C = the dividend's bytes up to its top non-zero one
__z80_ud_top:
	ld hl,__z80_acc+7
	ld c,8
__z80_ud_scan:
	ld a,(hl)
	or a
	jr nz,__z80_ud_found
	dec hl
	dec c
	jr nz,__z80_ud_scan
	ret			; a zero dividend: quotient and remainder 0
__z80_ud_found:
	; those bytes moved to the top of acc, zeros below them
	ld a,8
	sub c
	jr z,__z80_ud_bits
	ld e,a
	ld d,0
	ld hl,__z80_acc+7
	or a
	sbc hl,de
	ld de,__z80_acc+7
	ld b,0
	push af
	push bc
	lddr
	pop bc
	pop af
	ex de,hl
	ld b,a
__z80_ud_low:
	ld (hl),0
	dec hl
	djnz __z80_ud_low
__z80_ud_bits:
	; C*8 steps: tmp:acc shifted left, the remainder tried against op
	ld a,c
	add a,a
	add a,a
	add a,a
	ld c,a
__z80_ud_step:
	ld hl,__z80_acc
	ld b,8
	or a
__z80_ud_shacc:
	rl (hl)
	inc hl
	djnz __z80_ud_shacc
	ld hl,__z80_tmp
	ld b,8
__z80_ud_shtmp:
	rl (hl)
	inc hl
	djnz __z80_ud_shtmp
	; tmp -= op
	ld hl,__z80_op
	ld de,__z80_tmp
	ld b,8
	or a
__z80_ud_sub:
	ld a,(de)
	sbc a,(hl)
	ld (de),a
	inc hl
	inc de
	djnz __z80_ud_sub
	jr c,__z80_ud_back
	ld hl,__z80_acc
	inc (hl)		; the quotient bit (shifted in as 0)
	jr __z80_ud_next
__z80_ud_back:
	; tmp < op: added back
	ld hl,__z80_op
	ld de,__z80_tmp
	ld b,8
	or a
__z80_ud_add:
	ld a,(de)
	adc a,(hl)
	ld (de),a
	inc hl
	inc de
	djnz __z80_ud_add
__z80_ud_next:
	dec c
	jr nz,__z80_ud_step
	ret

.globl __z80_ulmod
__z80_ulmod:
	call __z80_uldiv
	ld hl,__z80_tmp
	ld de,__z80_acc
	ld bc,8
	ldir
	ret

; the 8 bytes at HL negated
__z80_lnegm:
	ld b,8
	or a
__z80_lnegm1:
	ld a,0
	sbc a,(hl)
	ld (hl),a
	inc hl
	djnz __z80_lnegm1
	ret

.globl __z80_ldiv
__z80_ldiv:
	ld a,(__z80_acc+7)
	ld hl,__z80_op+7
	xor (hl)
	push af			; S: the quotient's sign
	ld a,(__z80_acc+7)
	or a
	ld hl,__z80_acc
	call m,__z80_lnegm
	ld a,(__z80_op+7)
	or a
	ld hl,__z80_op
	call m,__z80_lnegm
	call __z80_uldiv
	pop af
	ret p
	ld hl,__z80_acc
	jr __z80_lnegm

.globl __z80_lmod
__z80_lmod:
	ld a,(__z80_acc+7)
	or a
	push af			; S: the dividend's sign, the remainder's
	ld hl,__z80_acc
	call m,__z80_lnegm
	ld a,(__z80_op+7)
	or a
	ld hl,__z80_op
	call m,__z80_lnegm
	call __z80_ulmod
	pop af
	ret p
	ld hl,__z80_acc
	jr __z80_lnegm
