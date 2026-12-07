; Z280: exts-a-high
; expect: 0xff
	.text
	ld a,0x80
	exts a
	ld l,h
	halt
