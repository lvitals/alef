; SUB flags (Z80)
; expect: 0x1a
	.text
	ld a,0x10
	sub 1
	push af
	pop hl
	halt
