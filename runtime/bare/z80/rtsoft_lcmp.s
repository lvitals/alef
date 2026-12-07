; Z80 (and its descendants) soft runtime: 64-bit integer comparison of
; __z80_acc against __z80_op: HL = -1, 0 or 1 (rtsoft_lcmp.l, in
; assembly).
.text
; signed: a sign the other lacks decides, else as unsigned
.globl __z80_lscmp
__z80_lscmp:
	ld hl,__z80_op
	ld de,7
	add hl,de
	ld a,(hl)
	ld hl,__z80_acc
	add hl,de
	xor (hl)
	and 0x80
	jrz __z80_lcmp
	ld a,(hl)
	and 0x80
	ld hl,1
	retz
	ld hl,-1
	ret

; unsigned: from the top byte down
.globl __z80_lcmp
__z80_lcmp:
	ld hl,__z80_op
	ld de,7
	add hl,de
	ex de,hl
	ld hl,__z80_acc
	ld bc,7
	add hl,bc
	ld b,8
__z80_lcmp1:
	ldade
	cp (hl)
	jrnz __z80_lcmp2
	dec hl
	dec de
	djnz __z80_lcmp1
	ld hl,0
	ret
__z80_lcmp2:
	ld hl,-1
	retnc
	ld hl,1
	ret
