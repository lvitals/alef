; bits 3/5 fixed
; expect: 6
	.text
	ld a,0x28
	or a
	push af
	pop hl
	halt
