; Z280: neg-hl
; expect: 0xfb
	.text
	ld hl,5
	neg hl
	halt
