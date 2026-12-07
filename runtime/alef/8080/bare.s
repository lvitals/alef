; libalef on a Z80-family machine with no operating system: the console
; is output port 0, and the end of the program is HALT with the exit code
; in HL (what the emulator's bare mode reports).
.text
.globl __alef_putc
__alef_putc:
	ld hl,2
	add hl,sp
	ld a,(hl)
	outa 0
	ret

; no console input: every read is the end of the input
.globl __alef_getc
__alef_getc:
	ld hl,-1
	ret

; no timer of its own: a board with one installs __alef_isr at its vector
.globl __alef_timerinit
__alef_timerinit:
	ld hl,0
	ret

.globl __alef_exit
__alef_exit:
	ld hl,2
	add hl,sp
	ld e,(hl)
	inc hl
	ld d,(hl)
	ex de,hl
	halt
