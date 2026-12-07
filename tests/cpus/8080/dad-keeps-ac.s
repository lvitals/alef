; DAD keeps AC
; expect: 0x12
	.text
	ld a,0x0f
	add 1
	ld hl,0
	ld de,0
	add hl,de
	push af
	pop hl
	halt
