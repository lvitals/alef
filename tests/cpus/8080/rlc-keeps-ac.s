; RLC keeps AC
; expect: 0x12
	.text
	ld a,0x0f
	add 1
	rlca
	push af
	pop hl
	halt
