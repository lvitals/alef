; MULT signed
; expect: 0xff
	.text
	ld a,0xfd
	ld b,5
	mult a,b
	ld l,h
	halt
