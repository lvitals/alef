; IXH on an eZ80
; expect: 0x12
	.text
	ld ixh,0x12
	ld a,ixh
	ld l,a
	halt
