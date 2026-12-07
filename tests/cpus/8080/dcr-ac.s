; DCR AC
; expect: 0x12
	.text
	ld a,0x11
	or a
	dec a
	push af
	pop hl
	halt
