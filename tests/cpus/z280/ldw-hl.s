; Z280: ldw-hl
; expect: 0x12
	.text
	ld hl,v
	ldw de,(hl)
	ld l,d
	halt
v: .byte 0x34,0x12
