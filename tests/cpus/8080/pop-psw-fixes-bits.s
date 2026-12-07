; POP PSW fixes bits
; expect: 0xd7
	.text
	ld hl,0xff
	push hl
	pop af
	push af
	pop hl
	halt
