; CP flags (8080)
; expect: 6
	.text
	ld a,0x10
	cp 1
	push af
	pop hl
	halt
