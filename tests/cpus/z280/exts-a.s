; Z280: exts-a
; expect: 0xfe
	.text
	ld a,0xfe
	exts a
	halt
