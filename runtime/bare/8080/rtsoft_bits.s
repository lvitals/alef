; Byte-vector helpers for the Z80-family soft runtime, strict 8080 code.
.text

__bb_arg0:
	ld hl,4
	add hl,sp
	jp __bb_word
__bb_arg1:
	ld hl,6
	add hl,sp
	jp __bb_word
__bb_arg2:
	ld hl,8
	add hl,sp
__bb_word:
	ld a,(hl)
	inc hl
	ld h,(hl)
	ld l,a
	ret

.globl __z80_bcopy8
__z80_bcopy8:
	call __bb_arg0
	ex de,hl
	call __bb_arg1
	ld b,8
__bb_copy:
	ld a,(hl)
	stade
	inc hl
	inc de
	dec b
	jpnz __bb_copy
	ret

.globl __z80_bclear8
__z80_bclear8:
	call __bb_arg0
	ld b,8
	xor a
__bb_clear:
	ld (hl),a
	inc hl
	dec b
	jpnz __bb_clear
	ret

.globl __z80_biszero8
__z80_biszero8:
	call __bb_arg0
	ld b,8
__bb_zero:
	ld a,(hl)
	or a
	jpnz __bb_false
	inc hl
	dec b
	jpnz __bb_zero
	ld hl,1
	ret
__bb_false:
	ld hl,0
	ret

.globl __z80_bskip
__z80_bskip:
	call __bb_arg1
	ex de,hl
	call __bb_arg0
	add hl,de
	ret

.globl __z80_bcmp_u8
__z80_bcmp_u8:
	call __bb_arg0
	ex de,hl
	call __bb_arg1
	ex de,hl
	ld b,7
__bb_cmp_seek:
	inc hl
	inc de
	dec b
	jpnz __bb_cmp_seek
	ld b,8
__bb_cmp:
	ldade
	ld c,a
	ld a,(hl)
	cp c
	jpc __bb_less
	jpnz __bb_greater
	dec hl
	dec de
	dec b
	jpnz __bb_cmp
	ld hl,0
	ret
__bb_less:
	ld hl,-1
	ret
__bb_greater:
	ld hl,1
	ret

.globl __z80_bsetbit
__z80_bsetbit:
	call __bb_arg1
	ld a,l
	and 7
	ld b,a
	ld a,l
	rrca
	rrca
	rrca
	and 31
	ld e,a
	ld d,0
	call __bb_arg0
	add hl,de
	ld a,1
__bb_set_shift:
	ld c,a
	ld a,b
	or a
	ld a,c
	jpz __bb_set_done
	add a
	dec b
	jp __bb_set_shift
__bb_set_done:
	or (hl)
	ld (hl),a
	ret

.globl __z80_bgetbit
__z80_bgetbit:
	call __bb_arg1
	ld a,l
	and 7
	ld b,a
	ld a,l
	rrca
	rrca
	rrca
	and 31
	ld e,a
	ld d,0
	call __bb_arg0
	add hl,de
	ld a,(hl)
__bb_get_shift:
	ld c,a
	ld a,b
	or a
	ld a,c
	jpz __bb_get_done
	or a
	rra
	dec b
	jp __bb_get_shift
__bb_get_done:
	and 1
	ld l,a
	ld h,0
	ret

.globl __z80_bshl1
__z80_bshl1:
	call __bb_arg0
	ld b,8
	or a
__bb_shl:
	ld a,(hl)
	adc a
	ld (hl),a
	inc hl
	dec b
	jpnz __bb_shl
	ret

.globl __z80_bshr1
__z80_bshr1:
	call __bb_arg0
	ld de,7
	add hl,de
	ld b,8
	or a
__bb_shr:
	ld a,(hl)
	rra
	ld (hl),a
	dec hl
	dec b
	jpnz __bb_shr
	ret

.globl __z80_badd8
__z80_badd8:
	call __bb_arg0
	ld b,h
	ld c,l
	call __bb_arg1
	ex de,hl
	call __bb_arg2
	ld a,(hl)
	or a
	; Eight unrolled bytes keep all three pointers in registers.
	ldade
	adc (hl)
	stabc
	inc hl
	inc de
	inc bc
	ldade
	adc (hl)
	stabc
	inc hl
	inc de
	inc bc
	ldade
	adc (hl)
	stabc
	inc hl
	inc de
	inc bc
	ldade
	adc (hl)
	stabc
	inc hl
	inc de
	inc bc
	ldade
	adc (hl)
	stabc
	inc hl
	inc de
	inc bc
	ldade
	adc (hl)
	stabc
	inc hl
	inc de
	inc bc
	ldade
	adc (hl)
	stabc
	inc hl
	inc de
	inc bc
	ldade
	adc (hl)
	stabc
	ret

.globl __z80_bsub8
__z80_bsub8:
	call __bb_arg0
	ld b,h
	ld c,l
	call __bb_arg1
	ex de,hl
	call __bb_arg2
	ex de,hl
	scf
	ldade
	cpl
	adc (hl)
	stabc
	inc hl
	inc de
	inc bc
	ldade
	cpl
	adc (hl)
	stabc
	inc hl
	inc de
	inc bc
	ldade
	cpl
	adc (hl)
	stabc
	inc hl
	inc de
	inc bc
	ldade
	cpl
	adc (hl)
	stabc
	inc hl
	inc de
	inc bc
	ldade
	cpl
	adc (hl)
	stabc
	inc hl
	inc de
	inc bc
	ldade
	cpl
	adc (hl)
	stabc
	inc hl
	inc de
	inc bc
	ldade
	cpl
	adc (hl)
	stabc
	inc hl
	inc de
	inc bc
	ldade
	cpl
	adc (hl)
	stabc
	ret

.globl __z80_bnot8
__z80_bnot8:
	call __bb_arg0
	ld b,8
__bb_not:
	ld a,(hl)
	cpl
	ld (hl),a
	inc hl
	dec b
	jpnz __bb_not
	ret

.globl __z80_bneg8
__z80_bneg8:
	call __bb_arg0
	ld b,8
	scf
__bb_neg:
	ld a,(hl)
	cpl
	adc 0
	ld (hl),a
	inc hl
	dec b
	jpnz __bb_neg
	ret

.globl __z80_accbyte
__z80_accbyte:
	call __bb_arg0
	ex de,hl
	ld hl,__z80_acc
	add hl,de
	ret

.globl __z80_opbyte
__z80_opbyte:
	call __bb_arg0
	ex de,hl
	ld hl,__z80_op
	add hl,de
	ret
