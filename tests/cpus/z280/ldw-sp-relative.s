; Z280: ldw-sp-relative
; expect: 0x5a
	.text
	ld hl,0x5a5a
	push hl
	ld hl,0
	ldw hl,(sp+0)
	pop de
	halt
