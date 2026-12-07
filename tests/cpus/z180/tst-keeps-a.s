; TST keeps A
; expect: 0x3c
	.text
	ld a,0x3c
	tst 0x0f
	ld l,a
	halt
