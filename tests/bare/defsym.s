; --defsym name=value: absolute symbols given to the linker
	.text
	call handler
	ld hl,(value+1)
