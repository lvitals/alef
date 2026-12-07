; LD (HL),rr
; expect: 0x66
	.text
	ld hl,v
	ld bc,0x5566
	ld (hl),bc
	ld hl,(v)
	halt
v: .byte 0,0
