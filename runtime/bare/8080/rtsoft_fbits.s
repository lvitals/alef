; IEEE-754 binary64 packing, unpacking and classification for the whole
; Z80 family, written in the strict 8080 subset.  Arguments use the native
; C ABI: return address, then 16-bit words on the stack.
.text

; Argument-word readers used only with the caller's stack otherwise
; untouched.  The helper's own return address accounts for the extra 2.
__fb_arg0:
	ld hl,4
	add hl,sp
	jp __fb_word
__fb_arg1:
	ld hl,6
	add hl,sp
	jp __fb_word
__fb_arg2:
	ld hl,8
	add hl,sp
	jp __fb_word
__fb_arg3:
	ld hl,10
	add hl,sp
__fb_word:
	ld a,(hl)
	inc hl
	ld h,(hl)
	ld l,a
	ret

; B bytes from HL to DE.
__fb_copy:
	ld a,(hl)
	stade
	inc hl
	inc de
	dec b
	jpnz __fb_copy
	ret

.globl __z80_fpack
__z80_fpack:
	call __fb_arg0
	push hl
	call __z80_bclear8
	pop de
	call __fb_arg0
	ex de,hl
	call __fb_arg3
	ld b,6
	call __fb_copy

	; byte 6 = significand bits 48..51 | exponent bits 0..3.
	call __fb_arg2
	ld a,l
	and 15
	rlca
	rlca
	rlca
	rlca
	ld c,a
	call __fb_arg3
	ld de,6
	add hl,de
	ld a,(hl)
	and 15
	or c
	ld c,a
	call __fb_arg0
	ld de,6
	add hl,de
	ld (hl),c

	; byte 7 = exponent bits 4..10 | sign.
	call __fb_arg2
	ld a,l
	rrca
	rrca
	rrca
	rrca
	and 15
	ld c,a
	ld a,h
	rlca
	rlca
	rlca
	rlca
	and 112
	or c
	ld c,a
	call __fb_arg1
	ld a,h
	or l
	ld a,c
	jpz __fb_pack_pos
	or 128
__fb_pack_pos:
	ld c,a
	call __fb_arg0
	ld de,7
	add hl,de
	ld (hl),c
	ret

.globl __z80_funpack
__z80_funpack:
	call __fb_arg3
	push hl
	call __z80_bclear8
	pop de
	call __fb_arg3
	ex de,hl
	call __fb_arg0
	ld b,6
	call __fb_copy

	; sig[6] receives the stored fraction nibble.
	call __fb_arg0
	ld de,6
	add hl,de
	ld a,(hl)
	and 15
	ld c,a
	call __fb_arg3
	ld de,6
	add hl,de
	ld (hl),c

	; DE = the 11-bit exponent.
	call __fb_arg0
	ld de,6
	add hl,de
	ld a,(hl)
	rrca
	rrca
	rrca
	rrca
	and 15
	ld c,a
	inc hl
	ld a,(hl)
	and 127
	ld e,a
	ld d,0
	ld b,4
__fb_exp_shift:
	ld a,e
	add a
	ld e,a
	ld a,d
	adc a
	ld d,a
	dec b
	jpnz __fb_exp_shift
	ld a,e
	or c
	ld e,a
	call __fb_arg2
	ld (hl),e
	inc hl
	ld (hl),d

	; sign is a 16-bit C int containing zero or one.
	call __fb_arg0
	ld de,7
	add hl,de
	ld a,(hl)
	add a
	ld de,0
	jpnc __fb_sign_done
	inc de
__fb_sign_done:
	call __fb_arg1
	ld (hl),e
	inc hl
	ld (hl),d

	; Normal finite values have the implicit bit 52.
	call __fb_arg2
	ld e,(hl)
	inc hl
	ld d,(hl)
	ld a,d
	or e
	jpz __fb_unpack_done
	ld a,d
	cp 7
	jpc __fb_unpack_hidden
	ld a,e
	cp 255
	jpz __fb_unpack_done
__fb_unpack_hidden:
	call __fb_arg3
	ld de,6
	add hl,de
	ld a,(hl)
	or 16
	ld (hl),a
__fb_unpack_done:
	ret

; Return HL=1 when the exponent is 0x7ff, otherwise HL=0.  On success
; DE points at byte 6 and C contains its low fraction nibble.
__fb_special:
	ld de,6
	add hl,de
	ex de,hl
	ldade
	ld c,a
	and 240
	cp 240
	jpz __fb_special_hi
	ld hl,0
	ret
__fb_special_hi:
	inc de
	ldade
	and 127
	cp 127
	jpz __fb_special_yes
	ld hl,0
	ret
__fb_special_yes:
	ld a,c
	and 15
	ld c,a
	ld hl,1
	ret

.globl __z80_fisnan
__z80_fisnan:
	call __fb_arg0
	call __fb_special
	ld a,h
	or l
	retz
	; Any fraction bit makes a NaN.
	ld a,c
	or a
	jpnz __fb_true
	call __fb_arg0
	ld b,6
__fb_nan_loop:
	ld a,(hl)
	or a
	jpnz __fb_true
	inc hl
	dec b
	jpnz __fb_nan_loop
	ld hl,0
	ret
__fb_true:
	ld hl,1
	ret

.globl __z80_fisinf
__z80_fisinf:
	call __fb_arg0
	call __fb_special
	ld a,h
	or l
	retz
	; C from __fb_special is the fraction nibble.
	ld a,c
	or a
	jpnz __fb_false
	call __fb_arg0
	ld b,6
__fb_inf_loop:
	ld a,(hl)
	or a
	jpnz __fb_false
	inc hl
	dec b
	jpnz __fb_inf_loop
	ld hl,1
	ret
__fb_false:
	ld hl,0
	ret

.globl __z80_fiszero
__z80_fiszero:
	call __fb_arg0
	ld b,6
__fb_zero_loop:
	ld a,(hl)
	or a
	jpnz __fb_false
	inc hl
	dec b
	jpnz __fb_zero_loop
	ld a,(hl)
	and 15
	jpnz __fb_false
	inc hl
	ld a,(hl)
	and 127
	jpnz __fb_false
	ld hl,1
	ret

.globl Inf
Inf:
	ld hl,__z80_acc
	push hl
	call __z80_bclear8
	pop de
	ld hl,__z80_acc
	ld de,6
	add hl,de
	ld (hl),240
	inc hl
	ld (hl),127
	; Negative C int argument sets the sign bit.
	ld hl,2
	add hl,sp
	inc hl
	ld a,(hl)
	add a
	jpnc __fb_inf_done
	ld hl,__z80_acc
	ld de,7
	add hl,de
	ld a,(hl)
	or 128
	ld (hl),a
__fb_inf_done:
	ret

.globl __z80_dneg
__z80_dneg:
	ld hl,__z80_acc
	ld de,7
	add hl,de
	ld a,(hl)
	xor 128
	ld (hl),a
	ret
