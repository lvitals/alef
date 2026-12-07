; IMAGE/SEGMENT/RAW (tests/bare/segment/image.mem): main at 0x0000 refers
; to a function of a segment that runs at 0x9000
	.text
	ld hl,segfn
	call segfn
	halt
