; Bare z80 (-ffreestanding) stubs for tests/run-bare-tests.sh, run under
; `tools/cpm -b`: HALT ends the run with exit code L; OUT (0),A is the console.
.text
.globl bare_exit
bare_exit:
	ld hl,2
	add hl,sp
	ld e,(hl)
	inc hl
	ld d,(hl)
	push de
	pop hl
	halt

.globl bare_putc
bare_putc:
	ld hl,2
	add hl,sp
	ld a,(hl)
	outa 0
	ret
