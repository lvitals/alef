; EXX swaps BC/DE/HL with the alternate set
; expect: 7
	.text
	ld hl,7
	exx
	ld hl,9
	exx
	halt
