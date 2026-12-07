; SUB AC no borrow
; expect: 0x16
	.text
	ld a,0x13
	sub 1
	push af
	pop hl
	halt
