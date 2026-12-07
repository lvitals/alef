; LEA rr,IX+d
; expect: 0xfd
	.text
	ld ix,0x1000
	lea hl,ix-3
	halt
