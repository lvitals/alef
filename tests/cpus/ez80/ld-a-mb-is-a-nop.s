; LD A,MB is a two-cycle NOP in Z80 mode: A stays
; expect: 5
	.text
	ld a,5
	ldamb
	ldmba
	ld l,a
	halt
