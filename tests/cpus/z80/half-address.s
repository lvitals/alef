; one byte of a symbol's address (`sym & 0xFF`, `sym >> 8`), filled in by
; the linker: an address stored a byte at a time, and compared a byte at
; a time
; expect: 42
	.text
start:	ld hl,buf
	ld (hl),target & 0xFF
	inc hl
	ld (hl),target >> 8
	ld hl,(buf)		; the two halves: the address
	ld de,target
	or a
	sbc hl,de
	jr nz,bad
	ld a,(target+0x100)>>8	; the high byte of a symbol plus a constant
	sub target>>8		; 1
	add a,41
	ld l,a
	halt
bad:	ld l,0
	halt
target:	nop
	.data
buf:	.dw 0
