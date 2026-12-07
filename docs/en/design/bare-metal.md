# Bare metal (freestanding) builds

> Companion to Chapter 13 of the book (*Freestanding and bare-metal
> execution*). This page is the practical reference: options, products,
> boards and memory maps.

`alefc` can build programs for x86_64, riscv64 and z80 that assume **no
operating system and no runtime**: no libc, no `libalefrt`, no dynamic
loader, no CP/M. Only the code you give it is linked.

Preferred spelling is a **named product** (`products/*.mk`):

```
alefc --target=z80-bare     -o out main.l [more.l|.s|.o ...]
alefc --target=amd64-bare   [-mstack=ADDR] [--org=ADDR] -o out ...
alefc --target=riscv64-bare [-mstack=ADDR] [--org=ADDR] -o out ...
```

Equivalent flag forms (still supported):

```
alefc -march=<arch> -ffreestanding [-mstack=ADDR] [--format=bin [--org=ADDR]] -o out ...
alefc --target=<arch>-unknown-none  ...        # LLVM triple ("-elf" also works)
```

### Triple / arch aliases

| Spelling | Resolves to |
|----------|-------------|
| `--target=z80-bare` | product (preferred) |
| `--target=z80-unknown-none` | same as `z80-bare` |
| `--target=z80-unknown-elf` | freestanding z80 (raw `.bin` via z80 rule; not a product name) |
| `--target=z80-cpm` | product (preferred for CP/M) |
| `--target=z80-unknown-cpm` | same as `z80-cpm` |
| `--target=amd64-bare` / `x86_64-bare` | product |
| `--target=amd64-unknown-none` | same as `amd64-bare` (`amd64` arch → `x86_64`) |
| `--target=riscv64-bare` | product (raw bin) |
| `--target=riscv64-unknown-none` | same as `riscv64-bare` |
| `--target=riscv64-unknown-elf` | freestanding ELF (qemu-user; not raw) |
| `-march=z80` alone (no `--target`) | **compat:** still CP/M `.COM` + `libcpm` (prefer `--target=z80-cpm`) |
| `-march=z80 -ffreestanding` / `-mabi=bare` | bare ISA image (no CP/M) |

New code should name a **product** (`--target=z80-cpm`, `--target=z80-bare`, …).
`-march=` is the ISA knob; platform/runtime come from `--target=` / board /
`-ffreestanding`.

| option / product | meaning |
|---|---|
| `--target=*-bare` | product: freestanding + default `--format=bin`. `z80-bare` also defaults `--org=0`. |
| `--target=z80-cpm` | hosted CP/M: `-march=z80`, raw `.COM` at `0x100`, links `libcpm` (not freestanding). |
| `-ffreestanding` | bare metal: code generation assumes no OS (below) and the link is static with no implicit libraries. Implied by `*-bare`, by a triple whose OS field is `none`/`elf`/`bare`, and by `-mabi=bare`. |
| `-nostdlib` | only the link half: no implicit runtime libraries (`libcpm-z80.a`). |
| `-mstack=ADDR` | initial stack pointer set by the entry code (`main`). Without it, x86_64/riscv64 keep whatever the loader gave; z80 uses `ld sp,0` (top of RAM). |
| `--format=bin` | raw image (code, then data) instead of ELF. Default for every z80 build and for `*-bare` products. Hosted freestanding without a product still defaults to ELF (handy for `qemu-user`). |
| `--org=ADDR` | load address of a raw image. `z80-bare` defaults to `0` (reset vector); CP/M / `z80-cpm` keep `0x100`. Ignored when `--script=` is set (script supplies bases). |
| `--script=file` | memory map for raw images (`machines/*.mem`). Places `.text` / `.data`/`.bss` in MEMORY regions (ROM vs RAM). ISA-agnostic — boards bring scripts, not backends. Also `-T file`. |
| `--board=name` | machine descriptor (`machines/<name>.board`): selects a **product target** + optional `--script=`. Does not add a compiler backend. |

## Boards (`--board=`)

A board is hardware/machine metadata over an existing target:

```
# machines/z80-romram.board
target z80-bare
script z80-romram.mem
```

```
alefc --board=z80-romram -o fw.bin main.l exit.s
```

Parsed inside `alefc` (C). The driver is part of the self-host path
(`make` rebuilds it with `alefc -6`); board discovery uses no host text
utilities. Search: `ALEF_BOARDDIR`, `ALEF_ROOT/machines`, tree next to
`ALEFINC`, `machines/` in the cwd. A board's `script` is resolved next to
the board file first.

## Memory maps (`--script=`)

Raw binary alone does not define ROM/RAM. A small script does:

```
MEMORY
{
    ROM  0x0000  32K
    RAM  0x8000  32K
}
STACK TOP
```

First region → `.text`; second → `.data`/`.bss`. `STACK TOP` is the top of
the last region (exported as `__stack`). `LOAD ROM` (naming the first
region) makes the image a ROM alone, as GNU ld's `AT>ROM`: code, `.rodata`
and the load image of `.data` are in it, and the program's startup code
copies `__data_load_start` to `__data_start`..`__data_end` and clears
`__bss_start`..`__bss_end` (`__load_end` is the first byte past the image;
`machines/z80-romload.mem`,
`tests/bare/romload_crt0.S`). `FILL <byte>` (with `LOAD`) pads the image
with that byte to the whole first region, as GNU ld's `FILL`: a cartridge
of fixed size (`tests/bare/romfill.mem`). `IMAGE <size>` makes the image
larger than the first region (a mapped ROM); `SEGMENT <offset> <address>
<size> <object>...` puts the code and `.rodata` of those objects at
<offset> of the image, linked to run at <address> (a mapper segment, in
the same link: both sides see each other's symbols); `RAW <offset>
<file>` copies a file there; `LOAD <region> AT <offset>` puts the
first region at that offset of an `IMAGE` (`tests/bare/segment/`). The Z80
back-end puts `const` data in `.rodata`, so it stays in the ROM. Examples: `machines/z80-flat.mem`,
`machines/z80-romram.mem`, `machines/z80-cpm.mem`.

```
alefc --target=z80-bare --script=machines/z80-romram.mem -o fw.bin main.l
```

## What changes with `-ffreestanding` / `*-bare`

* **`main` is the entry point** and there is nothing to return to. Falling
  off the end of `main` parks the CPU in a loop (z80: `halt`, riscv64/x86_64:
  a jump to self). With `-nostartfiles` (z80) no entry code is emitted
  and `main` is an ordinary function: the program brings the startup code
  that calls it (a cartridge header, a boot sector).
* **`exit()` is an ordinary function.** The Linux `exit` syscall (x86_64,
  riscv64) and the CP/M exit-code convention (z80) are no longer generated;
  supply your own if you call it.
* **Raw images start at the first byte.** The object that defines `main`
  begins with a jump to it (`jp main`, `jal zero,main`, `jmp main`), so put
  that file first on the command line. ELF outputs use `main` as `e_entry`.
* **No `print`/`sprint`/…** and no `<alef.h>` implementations: those live in
  the OS-specific runtimes. z80 still links `rtsoft-z80.a` from
  `runtime/bare/z80/` (soft long/float arithmetic, only pulled in when used).
* Console, exit and device access are yours to provide, typically as a few
  lines of assembly (`.s` inputs are assembled with `alef-as`), e.g. a
  `bare_exit` stub — see `tests/bare/`.

## Notes per architecture

* **z80** — the image begins `ld sp,<stack>` / `jp main`. Run it in the
  emulator's bare mode, `tools/cpm/cpm -b[org] image.bin`: no CP/M page 0,
  BDOS or BIOS (all 64K is RAM, so `ld sp,0` is safe), execution starts at
  `org` (default 0, e.g. `-b0x100` for `--org=0x100`), `OUT (0),A` / `IN A,(0)`
  are the console (`IN A,(1)` = input ready), and `HALT` ends the run with exit code = register L. With `-i disk.img` a raw disk image is attached: ports `0x11`/`0x12` select a 512-byte sector (`-j` attaches a second image as drive 1: `OUT 0x15` selects the drive, `IN 0x15` = present), `0x13` = 1 loads it into a buffer / 2 stores the buffer, `0x14` is the buffer (`INIR`/`OTIR` 512 bytes). End of input on the console ends the run. `../cpm-msx` boots CP/M 2.2 this way.
* **riscv64** — `-mstack` is materialised with `lui`/`addi` (a 64-bit sequence
  for RAM above 2 GiB, e.g. `0x80100000` on QEMU `virt`). No `mhartid`,
  `.bss` or trap setup is done: add it in an assembly stub if you need it.
* **x86_64** — no GDT/paging/mode setup; the entry runs in whatever mode the
  loader left the CPU in (`-mstack` sets `rsp`). A raw image suits a stage-2
  loader (`--target=amd64-bare`); the ELF form (`-march=x86_64 -ffreestanding`
  without a bare product) runs under Linux/`qemu-user` for testing.

Tests: `make test-bare` (part of `make test`).
