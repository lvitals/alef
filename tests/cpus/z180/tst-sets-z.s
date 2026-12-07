; TST sets Z
; expect: 1
	.text
	ld a,0xf0
	ld b,0x0f
	tst b
	ld l,1
	jpz x
	ld l,0
x: halt
