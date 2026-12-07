; Z280: lda-sp
; expect: 0x10
	.text
	ld sp,0x8000
	lda hl,(sp+0x10)
	halt
