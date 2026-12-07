; Z80 soft runtime: the IX frame of a function whose first arguments
; arrive in BC, DE and HL (regparm), made by a call that keeps every
; register; the function pushes them next -
;
;	call __z80_enterr
;	push bc
;	...
;	jp __z80_leave
;
; On its own, apart from rtsoft_enter.s: only the programs with such
; functions carry it.
.text
.globl __z80_enterr
__z80_enterr:
	ex (sp),ix
	push ix
	ld ix,2
	add ix,sp
	ret
