; 8080 code runs
; expect: 3
	.text
	ld b,3
	ld l,0
x: inc l
	dec b
	jpnz x
	halt
