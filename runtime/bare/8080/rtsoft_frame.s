; 8080 soft runtime: moving wide values between a function's frame and
; the __z80_acc/__z80_op cells, for the code generator. The 8080 addresses
; a frame from SP: a frame cell is named by the two bytes after the call -
; its distance from SP at the call - and the helper returns past them:
;
;	call __z80_lda8
;	.byte k & 255, k >> 8
;
; The same helpers as the Z80's (runtime/bare/z80/rtsoft_frame.s); each
; may change AF, BC, DE and HL.
.text

; HL = the caller's SP + k, k the two bytes after the call to the helper
; that called this
__z80_fa:
	pop bc
	pop hl
	ld e,(hl)
	inc hl
	ld d,(hl)
	inc hl
	push hl
	push bc
	ld hl,4
	add hl,sp
	add hl,de
	ret

; B bytes from (HL) to (DE)
__z80_fcopy:
	ld a,(hl)
	stade
	inc hl
	inc de
	dec b
	jpnz __z80_fcopy
	ret

.globl __z80_lda8
__z80_lda8:
	call __z80_fa
	ld de,__z80_acc
	ld b,8
	jp __z80_fcopy

.globl __z80_ldo8
__z80_ldo8:
	call __z80_fa
	ld de,__z80_op
	ld b,8
	jp __z80_fcopy

; 4 bytes from (HL) to (DE), then 4 more: zeros, or the sign of the last
__z80_ld4u:
	ld b,4
	call __z80_fcopy
	xor a
	jp __z80_fill4
__z80_ld4s:
	ld b,4
	call __z80_fcopy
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
	jp __z80_ld4u

.globl __z80_lda4s
__z80_lda4s:
	call __z80_fa
	ld de,__z80_acc
	jp __z80_ld4s

.globl __z80_ldo4u
__z80_ldo4u:
	call __z80_fa
	ld de,__z80_op
	jp __z80_ld4u

.globl __z80_ldo4s
__z80_ldo4s:
	call __z80_fa
	ld de,__z80_op
	jp __z80_ld4s

.globl __z80_sta8
__z80_sta8:
	call __z80_fa
	ex de,hl
	ld hl,__z80_acc
	ld b,8
	jp __z80_fcopy

.globl __z80_sta4
__z80_sta4:
	call __z80_fa
	ex de,hl
	ld hl,__z80_acc
	ld b,4
	jp __z80_fcopy

.globl __z80_acc2op
__z80_acc2op:
	ld hl,__z80_acc
	ld de,__z80_op
	ld b,8
	jp __z80_fcopy

; acc = HL, extended to 8 bytes
.globl __z80_hl2accu
__z80_hl2accu:
	xor a
	jp __z80_hl2acc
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
	dec b
	jpnz __z80_hl2acc1
	ret

; acc = the 8 bytes after the call; return past them
.globl __z80_ldk8
__z80_ldk8:
	pop hl
	ld de,__z80_acc
	ld b,8
	call __z80_fcopy
	jphl

; The 16-bit word of a frame cell, the same way named (the 8080 only: the
; Z80 reaches its cells with (ix+d)):
;	__z80_ldw	HL = the word; keeps DE
;	__z80_ldwde	DE = the word; keeps HL
;	__z80_stw	the word = HL; keeps DE
.globl __z80_ldw
__z80_ldw:
	pop hl
	ld c,(hl)
	inc hl
	ld b,(hl)
	inc hl
	push hl
	ld hl,2
	add hl,sp
	add hl,bc
	ld a,(hl)
	inc hl
	ld h,(hl)
	ld l,a
	ret

.globl __z80_ldwde
__z80_ldwde:
	exsphl
	ld c,(hl)
	inc hl
	ld b,(hl)
	inc hl
	exsphl
	push hl
	ld hl,4
	add hl,sp
	add hl,bc
	ld e,(hl)
	inc hl
	ld d,(hl)
	pop hl
	ret

.globl __z80_stw
__z80_stw:
	exsphl
	ld c,(hl)
	inc hl
	ld b,(hl)
	inc hl
	exsphl
	push hl
	ld hl,4
	add hl,sp
	add hl,bc
	pop bc
	ld (hl),c
	inc hl
	ld (hl),b
	ret
