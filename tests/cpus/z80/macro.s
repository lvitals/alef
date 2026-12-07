; .macro/.endm: \param replaced by the argument, \@ unique per
; expansion (a label of its own each time); a label before a use
; expect: 21
	.macro	addto	reg, n
	ld	b,\n
loop\@:	inc	\reg
	djnz	loop\@
	.endm

	.macro	twice
	addto	a, 3
	.endm

	.text
start:	xor	a
here:	addto	a, 5
	twice
	twice
	addto	a, 10
	ld	l,a
	halt
