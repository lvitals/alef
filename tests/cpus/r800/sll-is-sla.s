; CB 30 (the Z80's undocumented SLL) behaves as SLA on the R800: bit 0 is 0
; expect: 0x02
	.text
	ld l,0x81
	.byte 0xcb,0x35
	halt
