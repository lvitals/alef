; Z80 soft runtime (and the processors descending from the Z80): moving
; wide values between a function's frame and the __z80_acc/__z80_op
; cells, for the code generator. A frame cell is named by the byte after
; the call - its (ix+d) displacement - and the helper returns past it:
;
;	call __z80_lda8
;	.byte d
;
; (a displacement past -127..127: .byte 0x80 and the 16-bit one);
; __z80_lda8/4s/4u, __z80_ldo8/4s/4u: acc (op) = the cell, a 4-byte one
; extended by sign or with zeros; __z80_sta8/4: the cell = acc;
; __z80_acc2op: op = acc; __z80_hl2accs/u: acc = HL extended;
; __z80_ldk8: acc = the 8 bytes after the call.
; Each may change AF, BC, DE and HL.
.text

; HL = IX + d, d the byte after the call to the helper that called this
; - or, when that byte is 0x80, the 16-bit displacement after it
__z80_fa:
	pop bc
	pop hl
	ld e,(hl)
	inc hl
	ld a,e
	cp 0x80
	jrnz __z80_fa1
	ld e,(hl)
	inc hl
	ld d,(hl)
	inc hl
	jr __z80_fa2
__z80_fa1:
	add a
	sbc a
	ld d,a
__z80_fa2:
	push hl
	push bc
	push ix
	pop hl
	add hl,de
	ret

.globl __z80_lda8
__z80_lda8:
	call __z80_fa
	ld de,__z80_acc
	ld bc,8
	ldir
	ret

.globl __z80_ldo8
__z80_ldo8:
	call __z80_fa
	ld de,__z80_op
	ld bc,8
	ldir
	ret

; 4 bytes from (HL) to (DE), then 4 more: zeros, or the sign of the last
__z80_ld4u:
	ld bc,4
	ldir
	xor a
	jr __z80_fill4
__z80_ld4s:
	ld bc,4
	ldir
	dec de
	ldade
	inc de
	add a
	sbc a
__z80_fill4:
	stade
	inc de
	stade
	inc de
	stade
	inc de
	stade
	ret

.globl __z80_lda4u
__z80_lda4u:
	call __z80_fa
	ld de,__z80_acc
	jr __z80_ld4u

.globl __z80_lda4s
__z80_lda4s:
	call __z80_fa
	ld de,__z80_acc
	jr __z80_ld4s

.globl __z80_ldo4u
__z80_ldo4u:
	call __z80_fa
	ld de,__z80_op
	jr __z80_ld4u

.globl __z80_ldo4s
__z80_ldo4s:
	call __z80_fa
	ld de,__z80_op
	jr __z80_ld4s

.globl __z80_sta8
__z80_sta8:
	call __z80_fa
	ex de,hl
	ld hl,__z80_acc
	ld bc,8
	ldir
	ret

.globl __z80_sta4
__z80_sta4:
	call __z80_fa
	ex de,hl
	ld hl,__z80_acc
	ld bc,4
	ldir
	ret

.globl __z80_acc2op
__z80_acc2op:
	ld hl,__z80_acc
	ld de,__z80_op
	ld bc,8
	ldir
	ret

; acc = HL, extended to 8 bytes
.globl __z80_hl2accu
__z80_hl2accu:
	xor a
	jr __z80_hl2acc
.globl __z80_hl2accs
__z80_hl2accs:
	ld a,h
	add a
	sbc a
__z80_hl2acc:
	ld __z80_acc,hl
	ld hl,__z80_acc
	inc hl
	inc hl
	ld b,6
__z80_hl2acc1:
	ld (hl),a
	inc hl
	djnz __z80_hl2acc1
	ret

; acc = the 8 bytes after the call; return past them
.globl __z80_ldk8
__z80_ldk8:
	pop hl
	ld de,__z80_acc
	ld bc,8
	ldir
	jphl

; The 16-bit word of a frame cell, the same way named; the registers to
; keep wait in the alternate set (EXX), the stack holding the call's:
;	__z80_ldw	HL = the word; keeps DE
;	__z80_ldwde	DE = the word; keeps HL
;	__z80_stw	the word = HL; keeps DE
.globl __z80_ldw
__z80_ldw:
	exx
	call __z80_fa
	ld a,(hl)
	inc hl
	ld h,(hl)
	ld l,a
	push hl
	exx
	pop hl
	ret

.globl __z80_ldwde
__z80_ldwde:
	exx
	call __z80_fa
	ld e,(hl)
	inc hl
	ld d,(hl)
	push de
	exx
	pop de
	ret

.globl __z80_stw
__z80_stw:
	exx
	call __z80_fa
	push hl
	exx
	exsphl
	pop bc
	ld (hl),c
	inc hl
	ld (hl),b
	ret
