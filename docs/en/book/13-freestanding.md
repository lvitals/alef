# Chapter 13. Freestanding and bare-metal execution

`alefc` can build programs for x86_64, riscv64 and z80 that assume **no operating system and no implicit runtime**: no host libc, no `libalefrt`, no dynamic loader, no CP/M. Only the code you give it (and any library you name, such as the bare profile of `alef/libc`) is linked.

```
alefc -march=<arch> -ffreestanding [-mstack=ADDR] [--format=bin [--org=ADDR]] -o out main.l [more.l|.s|.o ...]
alefc --target=<arch>-unknown-none  ...        # same thing ("-elf" also works)
```

## 13.1 Options

| Option | Meaning |
|---|---|
| `-ffreestanding` | Bare metal: code generation assumes no OS (13.2) and the link is static with no implicit libraries. Implied by a `--target` whose OS field is `none` or `elf` (e.g. `--target=z80-unknown-none`) and by `-mabi=bare`. |
| `-nostdlib` | Only the link half: no implicit runtime libraries (`libcpm-z80.a`). |
| `-mstack=ADDR` | Initial stack pointer set by the entry code (`main`). Without it, x86_64/riscv64 keep whatever the loader gave; z80 uses `ld sp,0` (top of RAM). |
| `--format=bin` | Raw image (code, then data) instead of ELF. Always the default for z80. |
| `--org=ADDR` | Load address of a raw image. Bare z80 defaults to `0` (reset vector); CP/M keeps `0x100`. |

(The driver's usage line also lists `-6`, `-c`, `-static`, `-fstaticlibc`, `-e entry`, `-march/-mcpu/-mabi`, `--target=triple`, `-g`, `-g0`, `-s`, `-I dir`, `-D def`. `--target=<arch>-<vendor>-<os>-<abi>` follows LLVM/GCC triple convention and is only an alternate spelling of `-march/-mcpu/-mabi`: the vendor and OS fields are parsed and — apart from `none`/`elf` implying `-ffreestanding` — discarded; the ABI field is optional, matching triples such as `riscv64-unknown-elf`. `-g` is on by default and `-g0` disables DWARF; `-s` strips symbols.)

## 13.2 What changes with `-ffreestanding`

- **`main` is the entry point** and there is nothing to return to. Falling off the end of `main` parks the CPU in a loop (z80: `halt`; riscv64/x86_64: a jump to self).
- **`exit()` is an ordinary function.** The Linux `exit` syscall (x86_64, riscv64) and the CP/M exit-code convention (z80) are no longer generated; supply your own if you call it.
- **Raw images start at the first byte.** The object that defines `main` begins with a jump to it (`jp main`, `jal zero,main`, `jmp main`), so that file must be first on the command line. ELF outputs use `main` as `e_entry`.
- **No `print`/`sprint`/…** and no `<alef.h>` implementations: those live in the OS-specific runtimes. z80 still links `rtsoft-z80.a` (the compiler's own soft long/float arithmetic, pulled in only when used).
- Console, exit and device access are the programmer's to provide, typically as a few lines of assembly (`.s` inputs are assembled with `alef-as`), e.g. a `bare_exit` stub — see `tests/bare/`.

## 13.3 Notes per architecture

- **z80** — the image begins `ld sp,<stack>` / `jp main`. Run it in the emulator's bare mode, `tools/cpm/cpm -b[org] image.bin`: no CP/M page 0, BDOS or BIOS (all 64K is RAM, so `ld sp,0` is safe); execution starts at `org` (default 0; e.g. `-b0x100` for `--org=0x100`); `OUT (0),A` / `IN A,(0)` are the console (`IN A,(1)` = input ready); `HALT` ends the run with exit code = register L. With `-i disk.img` a raw disk image is attached: ports `0x11`/`0x12` select a 512-byte sector (`-j` attaches a second image as drive 1: `OUT 0x15` selects the drive, `IN 0x15` = present); port `0x13` = 1 loads the sector into a buffer, = 2 stores the buffer; `0x14` is the buffer (`INIR`/`OTIR` 512 bytes). End of input on the console ends the run. `../cpm-msx` boots CP/M 2.2 this way.
- **riscv64** — `-mstack` is materialised with `lui`/`addi` (a 64-bit sequence for RAM above 2 GiB, e.g. `0x80100000` on QEMU `virt`). No `mhartid`, `.bss` or trap setup is done: add it in an assembly stub if needed.
- **x86_64** — no GDT/paging/mode setup; the entry runs in whatever mode the loader left the CPU in (`-mstack` sets `rsp`). A raw image suits a stage-2 loader; the ELF form runs under Linux/`qemu-user` for testing.

Tests: `make test-bare` (part of `make test`).

## 13.4 Design notes

* **What "freestanding" means here.** The compiler's code generation assumes no operating system (entry, exit and the absence of runtime services as in 13.2), the link is static with no implicit libraries, and the C library used is the bare profile of `alef/libc` (Chapter 12), whose portable core needs only what the program's own platform layer supplies. A bare program that wants `printf` links the C library and provides the few hooks (console output, termination, heap) the bare profile leaves to the board or application.
* **Three ways to end a program** are provided by the profiles: a bare loop or `halt` (bare), a CP/M exit-code convention (the `cpm` profile) and the Linux `exit` system call (the `unix` profile); the choice is a platform-layer decision and never appears in the portable library.
* **Verification.** The bare tests build an image at address zero and a CP/M image at `0x100` for the Z80 and check console output and exit code in the emulator; RISC-V and x86-64 produce static executables and raw images that run under user-mode emulation or as ELF under Linux. A C99 program linked with only the target's `libc.a` and bare runtime is exercised by the library test that stages the sysroot. The Z80 emulator can additionally attach raw disk images (ports `0x11`–`0x15`), which is sufficient to boot CP/M 2.2 from a disk image on a bare Z80 machine.
