; CP/M BDOS entry for the Z80 backend (alef-cc/arch/z80).
;   int __cpm_bdos(int fn, int arg)
; fn -> C register, arg -> DE, BDOS called through the 0x0005 entry;
; returns register A zero-extended in HL. Backend convention: args
; pushed right to left (first at ix+4, second at ix+6), caller pops.
.text
.globl __cpm_bdos
__cpm_bdos:
	push ix
	ld ix,0
	add ix,sp
	ld c,(ix+4)
	ld e,(ix+6)
	ld d,(ix+7)
	call 5
	ld l,a
	ld h,0
	pop ix
	ret

; %f %e %g without rtcpm_flt.l: nothing printed, 0 returned (print
; writes '?'). The program that passes a float to a print function
; links rtcpm_flt.l, whose strong definition replaces this one.
.weak __cpm_fmtflt
__cpm_fmtflt:
	ld hl,0
	ret
