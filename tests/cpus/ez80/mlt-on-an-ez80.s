; MLT on an eZ80
; expect: 0x6e
	.text
	ld hl,0x0a0b
	mlt hl
	halt
