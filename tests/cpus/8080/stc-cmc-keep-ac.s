; STC/CMC keep AC
; expect: 0x12
	.text
	ld a,0x0f
	add 1
	scf
	ccf
	push af
	pop hl
	halt
