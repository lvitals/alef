; DCR AC borrow
; expect: 6
	.text
	ld a,0x10
	or a
	dec a
	push af
	pop hl
	halt
