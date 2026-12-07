; LD rr,(HL)
; expect: 0x43
	.text
	ld hl,v
	ld de,(hl)
	ld l,d
	halt
v: .byte 0x21,0x43
