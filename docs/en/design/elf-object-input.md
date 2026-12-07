# ELF object input in alef-ld

The linker accepts little-endian x86-64 ELF64 relocatable objects alongside
Alef Obj6 objects, either directly or as members of an `ar` archive. Archive
members participate in the existing symbol-based extraction. The linker reads
and relocates these objects itself; it does not invoke a system linker.

This lets a program link static libraries prebuilt by the system's
compiler — for example the `libtclstub8.6.a` a Tcl extension needs — without
rebuilding them.

Supported input includes executable and data `SHT_PROGBITS`, `SHT_NOBITS`,
ordinary `.init_array`/`.fini_array`, local and global symbols, weak definitions,
and hidden/protected visibility. Section alignment is preserved up to 4096
bytes, including alignment of text after the ELF headers and of BSS after
initialized data. Read-only sections remain read-only.

Supported x86-64 relocations are `64`, `PC32`, `PLT32`, `GOTPCREL`, `GOTPCRELX`,
and `REX_GOTPCRELX`. GOT loads and indirect calls/jumps use a GOT entry or are
relaxed when the symbol can be bound directly. ELF addends are preserved,
including displacements in instructions with trailing immediate operands.

This is not unrestricted ELF compatibility. Other machines, TLS input,
COMDAT/group sections, compressed or link-ordered allocated sections,
constructor priorities, executable-stack requirements, referenced absolute or
COMMON symbols, unresolved weak references, and unsupported relocations are
rejected. Debug sections are not imported, and this does not add runtime
unwind-table registration. Names are bounded by Obj6's existing symbol-name
limit. Alefc still emits Obj6 relocatable objects, not ELF ET_REL output.

`make test-elf-input` compiles fixtures with the host C compiler and links them
with alefc. It checks standalone objects, archives, PIE, fixed-address
executables, shared libraries loaded by a host-compiled process, PLT/GOT calls,
constructors, read-only data, initialized pointers, and 64/4096-byte alignment.
It is included in the amd64 host test selection.
