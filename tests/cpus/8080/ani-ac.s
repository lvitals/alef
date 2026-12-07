; ANI AC
; expect: 0x56
	.text
	ld a,0x01
	and 0x08
	push af
	pop hl
	halt
