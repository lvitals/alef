# R800 Documentation — Manual and Programming Reference

Updated: 2026-10-05. English Markdown edition of the material supplied by the user from the two linked pages. The manual sections retain their original numbering. Editorial notes and compiler recommendations are identified separately.

## Part I — R800 User’s Manual

**Preliminary version — ASCII Corporation, Systems Division — 1991-01-24**

Source: <https://map.grauw.nl/resources/cpu/r800_users_manual.php>

Original source images were posted by Kinnoji:

- <https://twitter.com/v9938/status/1124223395141308417>
- <https://twitter.com/v9938/status/1124296770270351360>

### 1. Features

1. A 16-bit ALU path accelerates arithmetic processing. The source states that a 16-bit arithmetic operation can execute in one system clock.
2. A 24-bit address space is supported. The built-in memory mapper has nine entries and permits expansion to 16 MB.
3. The integrated DRAM interface allows direct DRAM connection, includes a CAS-before-RAS refresh controller, and supports fast page-mode access.
4. A 28 MHz clock generator is built in.
5. Enhanced interrupts include indirect-addressing interrupts with seven priority levels.
6. Two DMA channels are built in.
7. The CPU clock is approximately 7 MHz. Most one-byte instructions can execute in one CPU clock.
8. The instruction set extends the Zilog Z80 instruction set. The source states support for all Z80 instructions, byte operations on IX/IY, multiplication, and a FAST mode performing block I/O transfers with one instruction fetch.
9. Bidirectional mapper address pins permit external access to the DRAM section by supplying addresses and `/ERAS` when the path is open.

**Editorial note:** The broad Z80 compatibility statement does not guarantee identical undocumented behavior. See Part II for specific differences.

### 7. Internal Extension Register

The R800 contains registers for interrupts, DMA, and memory mapping. Internal I/O registers are accessed with `/CSREG` low. When A0 is low, the register pointer is latched; when A0 is high, data is written. Each data write automatically increments the pointer, allowing rapid sequential register programming.

#### Internal register pointer — `/CSREG=L`, `A0=L`, read/write

| Bit | B7 | B6 | B5 | B4 | B3 | B2 | B1 | B0 |
|---|---|---|---|---|---|---|---|---|
| Field | — | IRA6 | IRA5 | IRA4 | IRA3 | IRA2 | IRA1 | IRA0 |

`IRA` means Internal Register Address. The dash at B7 is reproduced from the supplied source; no additional behavior is assigned to it here.

#### Internal register data — `/CSREG=L`, `A0=H`

| Bit | B7 | B6 | B5 | B4 | B3 | B2 | B1 | B0 |
|---|---|---|---|---|---|---|---|---|
| Field | DAT7 | DAT6 | DAT5 | DAT4 | DAT3 | DAT2 | DAT1 | DAT0 |

### 8. Interrupt Operation

The supplied transcription states that the R800 has four interrupt modes.

**Source gap:** It does not enumerate or describe those modes. No mode definitions, vector formats, or complete interrupt register map are available in the supplied text.

### 10. DMA Controller

The R800 includes channels DMA0 and DMA1. The source says that DMA0 “loses its priority first”; the supplied excerpt does not explain the arbitration rules further.

Each channel has:

| Register/function | Width |
|---|---|
| Source start address | 24 bits |
| Destination start address | 24 bits |
| Transfer count | 16 bits |
| Mode register | 8 bits |

The transfer count is 16 bits, while address counting is 24 bits. Consequently, a transfer can cross a 64 KB address boundary. This does not imply an unlimited transfer count.

The supplied text refers to the internal extension registers for programming details.

#### Source start address: lower address register — write only

| Bit | B7 | B6 | B5 | B4 | B3 | B2 | B1 | B0 |
|---|---|---|---|---|---|---|---|---|
| Field | A7 | A6 | A5 | A4 | A3 | A2 | A1 | A0 |

| Channel | Internal register address |
|---|---|
| DMA0 | `20h` |
| DMA1 | `30h` |

#### Source start address: middle address register

| Bit | B7 | B6 | B5 | B4 | B3 | B2 | B1 | B0 |
|---|---|---|---|---|---|---|---|---|
| Field | MA15 | MA14 | MA13 | A12 | A11 | A10 | A9 | A8 |

| Channel | Internal register address |
|---|---|
| DMA0 | `21h` |
| DMA1 | `31h` |

**Source gap:** The excerpt does not define the `MA` fields or supply the remaining source-address byte, destination-address register map, count register map, or mode bit assignments. These cannot be reconstructed reliably from the excerpt alone.

### 15. Instruction Execution

Instructions execute in SYSCLK units. SYSCLK is derived by dividing the crystal frequency by four: `SYSCLK = XTAL / 4`.

Instruction fetching and execution overlap. The next instruction is fetched while the current instruction executes. If an interrupt, bus request, or similar event prevents a prefetched instruction from executing, it is fetched again after servicing that event.

#### Figure 15-1 — interpretation of the supplied image

The upper panel shows instruction bytes fetched at PC, PC+1, PC+2, and PC+3. Instructions 1 and 4 are one byte each; instruction 2 is two bytes. Their execution overlaps subsequent fetch activity.

The lower panel illustrates interrupt handling: the second instruction’s byte is prefetched, interrupt processing intervenes, and that byte is fetched again before instruction 2 executes.

[Original Figure 15-1](https://map.grauw.nl/resources/cpu/r800_users_manual_figure15-1.jpg)

**Editorial note:** This description incorporates the image attached by the user. It is not a complete instruction timing table or a specification of all pipeline hazards.

## Part II — R800 Programming (MSX Wiki)

Source: <https://www.msx.org/wiki/R800_Programming>

The following is the technical body of the user-supplied page, reformatted into Markdown. Its examples are historical source listings, not tested programs produced for this document. Page navigation and site footer are omitted.

The R800 is the CPU of the MSX turbo R.
### How to change the CPU mode in assembly
#### BIOS routines

In MSX turbo R there are two CPU related BIOS-calls:

CHGCPU (#180) A-register contains the CPU-mode:

- 0 = Z80
- 1 = R800 (ROM)
- 2 = R800 (DRAM)

If bit 7 is set also CPU LED will be updated.

GETCPU (#183) A-register returns CPU-mode in same format as with CHGCPU. bits 2-7 are always "0".

Tip: to enable the turbo by software, it's best to use the following routine:


```assembly
CHGCPU	equ	0180h
 
ENATURBO:
	ld	A,(CHGCPU)
	cp	0C3h
	ld	a,82h              ; can be ld a,81h for R800 ROM if you wish
	call	z,CHGCPU
	;
```

This routine will enable the turbo on any machine that has the CHGCPU, without restricting it to MSX turbo R models. There are some turbo Z80 kits that implement the CHGCPU/GETCPU routines, but many will not have the DRAM mode off course. Their GETCPU always return ROM-mode when the turbo is enabled.
#### Deeper knowledge

The whole CPU control is handled by only two bits on the S1990. S1990 works so that you write register number to I/O port #E4 and then you read/write data using I/O port #E5. CPU mode handling is located in register 6.

Here is the meaning of the bits of register 6:

- bit 5: Processor mode (0=R800, 1=Z80)
- bit 6: ROM mode (0=DRAM, 1=ROM)

When you access Processor mode bit directly, the most important thing is that you keep track where both of the CPU's PC-registers point to. Also when you change from Z80 to R800 there seems to be a trick that should be used: in case of Z80 the code in BIOS uses OTIR to move wanted CPU mode to E5, but it also moves Z80 ROM mode request inside same instruction (2 byte move).

I think the reason for this might be that when R800 switches back to Z80 it does not leave busses fast enough and this trick is used to prevent conflict situation on data- and address bus. (OTIR it self makes sure that PC does not get increased too early and Z80 ROM was same request that was made by R800 anyway) This is however pure speculation.

If you want to know more about CPU change, here is how the CPU initialization & change happens in MSX turbo R BIOS:


```assembly
J0000:	DI				; Both Z80 and R800 will start execution from here (address 0)
	JP	J126B
 
;----------------------------------------
 
J126B:	NOP
	IN	A,(0F4H)
	BIT	7,A			; ´cold´ boot ?
	JR	Z,J127A			; yep,
	LD	A,80H
	CALL	C046A			; CHGCPU: Z80 mode, led changed
	DI
	JR	J1292			; start init
 
J127A:	BIT	5,A			; R800 initialized ?
	JR	NZ,J1295		; yep, continue
	OR	20H
	OUT	(0F4H),A
 
	LD	A,02H			; (A1ST has also PCM init here)
	OUT	(0A7H),A		; pause led off, turbo led off, b1=1
 
	LD	A,6
	OUT	(0E4H),A
	LD	HL,I04E5
	LD	BC,02E5H
	OTIR				; R800 ROM mode, Z80 waits here for the R800 to complete
J1292:	JP	J0416			; orginal init like in other MSX-computers
 
J1295:	IM	1
	XOR	A			; Z80 mode, led unchanged
	JP	J0489			; jump in CHGCPU to halt R800 and resume the Z80
 
 
----------------------------------------
;	Subroutine	CHGCPU
;	Inputs		A(b6-b0) = cpumode, A(b7) = update turboled
;	Outputs		________________________
 
; JP on #180 points to this address
 
C046A:	PUSH	AF
	AND	7FH
	CP	03H
	JR	NC,J0468		; invalid cpumode, quit
	POP	AF
	DI
	PUSH	HL
	PUSH	DE
	PUSH	BC
	PUSH	AF
	PUSH	IX
	PUSH	IY
	EXX
	EX	AF,AF'
	PUSH	HL
	PUSH	DE
	PUSH	BC
	PUSH	AF			; save all Z80 registers
	LD	A,I
	PUSH	AF			; save interrupttable pointer
	LD	(D.FFFD),SP		; save stackpointer
	EX	AF,AF'
J0489:	AND	83H
	LD	C,A
	LD	B,00H
	LD	HL,CASPRV
	LD	A,(HL)
	SLA	C
	RES	1,A
	JR	NZ,J049A		; R800, b1=0
	SET	1,A			; Z80, b1=1
J049A:	JR	NC,J04A2		; flag update turboled not set, turboled unchanged
	RES	7,A
	JR	Z,J04A2			; Z80, turboled off
	SET	7,A			; R800, turboled on
J04A2:	LD	(HL),A
	OUT	(0A7H),A
	LD	HL,I04E3
	ADD	HL,BC
	LD	A,6
	OUT	(0E4H),A
	IN	A,(0E5H)
	INC	B
	BIT	5,A
	JR	Z,J04B5
	INC	B
J04B5:	LD	C,0E5H
	OTIR
	DI
	NOP
	LD	SP,(D.FFFD)		; restore stackpointer
	POP	AF
	LD	I,A			; restore interrupttable pointer
	POP	AF
	POP	BC
	POP	DE
	POP	HL
	EXX
	EX	AF,AF'
	POP	IY
	POP	IX
	POP	AF
	POP	BC
	POP	DE
	POP	HL			; restore all Z80 registers
	EI
	RET
;----------------------------------------
 
I04E3:	DEFB	060H,060H		; Z80
I04E5:	DEFB	040H,060H		; R800 ROM
	DEFB	000H,060H		; R800 RAM
```

### Differences of R800 and Z80

Although most software works ok on R800 this is not 100% compatible with Z80
#### New instructions

R800 has some new instructions. MULUB does unsigned 8bit multiplication, and the MULUW instructions does 16bit unsigned multiplication. Please note that the R800 datasheet states that the instructions that are marked here with in RED are not guaranteed to work properly.
| Opcode | Mnemonic |
|---|---|
| ED F9  | MULUB A,A |
| ED C1  | MULUB A,B |
| ED C9  | MULUB A,C |
| ED D1  | MULUB A,D |
| ED D9  | MULUB A,E |
| ED E1  | MULUB A,H |
| ED E9  | MULUB A,L |
| ED C3  | MULUW HL,BC |
| ED D3  | MULUW HL,DE |
| ED E3  | MULUW HL,HL |
| ED F3  | MULUW HL,SP |

When using the MULUB instructions, the result is always stored to HL. While using the MULUW instructions the result is always stored to DE:HL

Execution time:

MULUB takes 14 T states + wait time (about 1.96 μs)
MULUW takes 36 T states + wait time (about 5.03 μs)

Flags state after execution:

S is reseted
Z is set when result is zero
H does not change
P/V is reseted0
N does not change
C is set when result doesn't fit in 8-bit (MULUB) or 16-bit (MULUW)
#### Changed instructions

Things that may cause (very rare) compatibility problems with Z80 software:

- Undocumented Z80-statements SLL have been replaced with mirrors of SLA in R800 mode (Opcodes CB 30 to CB 37 become as CB 20 to CB 27)
- Undocumented flags represented in bits 3 and 5 of the F register don't assume the same values as in Z80
- All statements for the registers IXH, IXL, IYH and IYL are official statements on R800.

(See this opcodes list for more details.)
### Trivia about the MSX turbo R CPU-modes

There seems to be lot of confusion of how MSX turbo R CPU modes work. This document tries to help preventing most common misunderstandings.
#### LED does not indicate which CPU is in use

The CPU LED has nothing to do with the CPU mode itself. This is a software controlled LED that is connected to I/O port #A7 bit 7.
#### R800 mode <> MSX-DOS2

There's no link between operating system and CPU mode. It is true that the MSX turbo R selects R800 as default CPU when MSX-DOS2 is started, but MSX-DOS2 works just as well with Z80. Although for example MSX-DOS1 boots with Z80, it can be used with R800 just as well. These are just software defaults that can be changed.
#### Old software can be run on R800

R800 and Z80 are very similar CPU's. Although R800 and Z80 have some minor differences, most Z80 software can run also on R800 without CPU related problems. R800 is however a much faster CPU and that may cause software to look or sound different. The problems are usually the same as with other MSX 7MHz upgrade kits that hobbyists have made. Most often the CPU itself is rarely the cause of problem.
#### "Z80, R800, R800 DRAM" doesn't automatically mean "Slow, Faster, Fastest"

Although speed increases like this in many cases there are also exceptions. R800 DRAM mode is faster than R800 mode only if the application uses BIOS calls. If you use for example SymbOS then you will not gain any speed but just loose 64kB of RAM. Also if the application is extremely VDP intensive the R800 may actually run slower than Z80. The EVA-player is good example of this.
#### DRAM mode can be used also on MSX-DOS1 and other older applications. DOS2 is not required

It is true that DRAM mode uses 4 last pages of memory mapper to store a copy of ROM, and therefore applications can't use this area when DRAM mode is in use.

However, DRAM mode was designed so that it looks like there is no RAM at all on these pages. This means that writing to these addresses don't have any effect and if you try to read this memory area you get only #FF as return. This means that usually programs just detect the mapper smaller than it actually is and don't even try to use this area. So, usually older applications work as well.

On MSX turbo R, MSX-DOS2 always reserves this space for DRAM mode by default and if you want to use it for other purposes, you need to request DOS2 to free it. (See DOS2 mapper support routines)
#### S1990 does not copy the BIOS to 4 last pages of mapper

The copying is done by CPU during boot. The routine can be found from SUB-ROM address #3F1C. S1990 can not execute any code or transfer data on memory.
#### Z80 DRAM mode is not a rumour

This mode is not supported by the BIOS routine, but it can be accessed by using hardware directly. The most easy way to access it is to execute:

 

```assembly
	XOR A
	CALL #180
	LD A,#20
	OUT (#E5),A
```

This will not increase the speed, but it can be used to enable running modified BIOS. Modifications need to be done in some ROM-modes because otherwise the memory is not available.
#### R800 and Z80 do not share any registers

When the CPU is switched, the CPU simply stops and keeps all the registers unchanged. The BIOS routine takes care that registers are copied from one CPU to another. In order to do that both CPU's must be guided to the same routine as they both start execution from address 0 when they are powered on for first time.

When the turbo R boots, S1990 will automatically select the Z80 ROM CPU mode. I/O port #F4 is used to keep track if the R800 CPU has been initialized or not.
### Example programs to change CPU

Here are some neat "trick"-programs that can be used to change CPU
#### Assembler

 

```assembly
; On MSX tR changeing CPU expetially on BASIC is usually hard. Either
; you have to write complex BASIC programs or you need to load some
; sort of BASIC extension to get needed functionality. Now there is
; finally one command solution called EasyCPU!
;
; Here is how you can use this program...
; 
; BASIC:
;
; BLOAD"EASYCPU.COM",R,<CPUMODE>
;
; DOS:
;
; EASYCPU <CPUMODE>
;
; <CPUMODE>:
; 0 = Z80
; 1 = R800 ROM
; 2 = R800 DRAM
;
; ~NYYRIKKI
;
 
        OUTPUT EASYCPU.COM
 
	CP 0
	ADD A,THEEND
	ADD A,1
	ADD A,0
 
	ORG 1
 
	LD HL,#2D
	LD A,#80
	CALL #C
	EX AF,AF'
	DEC SP
	LD DE,#309
	DEC SP
	POP HL
	LD A,L
	SUB E
	LD C,A
	LD B,H
	DEC H
	JR NZ,SKIP
	LD A,(#82)
	XOR #30
SKIP:
	EX AF,AF'
	CP D
	JR NZ,NOTR
	EX AF,AF'
	CP D
	JR NC,ICPU
	OR #80
	DW #80F7,384
	RET
NOTR:
	LD HL,NOTRTXT
	JR PRINT
ICPU:
	LD HL,ICPUTXT
PRINT:
	ADD HL,BC
	EX DE,HL
	LD C,L
	JP #F37D
 
NOTRTXT:
	DEFB "This program is for MSX tR only.",#D,#A,"$"
ICPUTXT:
	DEFB "Illegal CPU mode.",#D,#A,"$"
THEEND:
```


#### BASIC

 

```assembly
8728 DEFUSR=39+PEEK(-2385)+PEEK(-2384)*256:IFUSR(0)THENLINE>1COPY0&H80F6OR384ALLYOURBASEAREBELONGTOUS!
```

Change number after "LINE>" like this: 0 = Z80 (ROM) 1 = R800 (ROM) 2 = R800 (DRAM)

You can use this in your BASIC programs or if you type only this one line and save it with .COM extension you can use this program also in DOS. Example: SAVE"Z80.COM" _SYSTEM Z80

~NYYRIKKI

### Editorial notes on the supplied Wiki text

- The plain-text attachment loses the red highlighting used to identify multiplication operand forms that are not guaranteed. The table above preserves the listed encodings, but does not certify every form for default code generation.
- The explanation of the BIOS `OTIR` switching sequence is explicitly speculation in the source, not established hardware behavior.
- The copied BIOS disassembly contains references to external labels and machine-specific addresses. It is not a standalone assembly unit.
- The source spelling `P/V is reseted0` is retained in the transcript; its intended statement is that P/V is cleared.
- CPU mode, OS choice, BIOS mapping, and timing-sensitive I/O are platform concerns; they should remain distinct from the compiler ISA model.

## Part III — Compiler and Emulator Recommendations

These recommendations are separate from the reproduced source material.

- Model R800 as a distinct CPU target sharing the Z80 lowering infrastructure. Give it explicit multiplication capabilities and its own cost model.
- Keep CPU instruction selection separate from MSX BIOS support, CP/M services, and bare-metal startup. Selecting R800 should not automatically emit MSX calls.
- Specify pointer sizes, integer widths, stack layout, register preservation, and return conventions in an ABI document. Add banked-memory access only through an explicit ABI or runtime interface.
- Track `HL` and `DE:HL` result placement in register allocation. A multiplication must not overwrite live operands or values needed after the instruction.
- Select `MULUB` only when range analysis proves that both machine operands fit unsigned bytes. Source-level `char` types alone are insufficient because C integer promotions affect expression semantics.
- Use unsigned hardware products as building blocks for wider operations only after verifying carry propagation, signed corrections, and truncation rules.
- Preserve generic software routines for division and unsupported forms. Neither linked page establishes a hardware division instruction.
- Choose guaranteed multiplication operands from a verified datasheet or hardware test record before enabling them in default code generation. Keep uncertain forms experimental.

## 4. Recommended assembler and emulator validation

| Area | Suggested checks |
|---|---|
| Encoding | Independent expected bytes for each enabled operand form; reject unsupported combinations |
| Products | Zero, one, maximum operands, asymmetric values, and destination overlap |
| Flags | Seed every flag before execution; check changed and preserved bits separately |
| Compatibility | Check SLL/SLA behavior and index-register byte operations under the selected CPU |
| Wide arithmetic | Differential tests against a host implementation with explicit fixed-width semantics |
| Timing | Separate nominal instruction cost from memory waits and platform I/O delays |
| Platform | Test CPU switching only in an MSX-specific environment |

An emulator accepting an encoding is not evidence that real R800 hardware guarantees it. Keep encoding provenance and hardware validation results alongside instruction definitions. Functional instruction emulation and cycle-accurate platform emulation should have separate completion criteria.


## Coverage and remaining source gaps

This edition covers every technical section in the supplied manual text and every technical section and code example in the supplied Wiki attachment. It also describes the attached pipeline figure. It does not claim to be the complete historical R800 manual: sections 2–6, 9, and 11–14 are absent from the supplied transcription, and some included sections are fragmentary.

A complete implementation still requires verified operand guarantees, the full interrupt and internal register maps, DMA mode definitions, mapper semantics, and instruction timing details. No repository implementation was inspected or tested for this documentation task.

## Sources

1. [R800 User’s Manual — MSX Assembly Page](https://map.grauw.nl/resources/cpu/r800_users_manual.php), preliminary ASCII Corporation manual dated 1991-01-24; content supplied by the user.
2. [R800 Programming — MSX Wiki](https://www.msx.org/wiki/R800_Programming), page text supplied by the user as an attachment; page reports last modification on 2023-05-26.
3. [Figure 15-1](https://map.grauw.nl/resources/cpu/r800_users_manual_figure15-1.jpg), also supplied as an image attachment.

Site credits: MSX Assembly Page; Microcomputer & Related Culture Foundation. MSX is a trademark of MSX Licensing Corporation. Original source attribution and example author credits are retained in the technical transcript where supplied.