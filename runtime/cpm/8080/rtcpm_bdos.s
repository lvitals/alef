; CP/M BDOS entry for the 8080 backend (alef-cc/backend/8080).
;   int __cpm_bdos(int fn, int arg)
; fn -> C register, arg -> DE, BDOS called through the 0x0005 entry;
; returns register A zero-extended in HL. Backend convention: args
; pushed right to left, caller pops: on entry the return address is at
; (sp), fn at (sp+2), arg at (sp+4). The 8080 has no IX: the arguments
; are reached through HL, and the frame pointer (__z80_fp, in memory)
; is not touched.
.text
.globl __cpm_bdos
__cpm_bdos:
	ld hl,2
	add hl,sp
	ld c,(hl)
	inc hl
	inc hl
	ld e,(hl)
	inc hl
	ld d,(hl)
	call 5
	ld l,a
	ld h,0
	ret

; %f %e %g without rtcpm_flt.l: nothing printed, 0 returned (print
; writes '?'). The program that passes a float to a print function
; links rtcpm_flt.l, whose strong definition replaces this one.
.weak __cpm_fmtflt
__cpm_fmtflt:
	ld hl,0
	ret
