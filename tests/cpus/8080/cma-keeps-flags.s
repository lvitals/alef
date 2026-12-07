; CMA keeps flags
; expect: 0x12
	.text
	ld a,0x0f
	add 1
	cpl
	push af
	pop hl
	halt
