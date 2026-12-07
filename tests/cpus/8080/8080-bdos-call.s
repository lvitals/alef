; 8080 BDOS call
; expect: 0
; output: A
; cpm
	.text
	ld e,0x41
	ld c,2
	call 5
	jp 0
