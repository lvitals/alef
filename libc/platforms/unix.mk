# Unix (Linux) adaptation layer.  POSIX and everything that needs an operating
# system is deliberately not part of the C99 core contract: it is archived
# separately as libposix.a (everything beyond the core), next to crt1.o, the
# process entry point.  Link a program as
#   alefc -6 -static -e _start -nostdlib crt1.o prog.c libc.a libposix.a
LIBC_PLATFORM_SOURCES :=
LIBC_PLATFORM_LIB := libposix.a
LIBC_PLATFORM_CRT := crt1.s
LIBC_EXTENSION_SOURCES := $(LIBC_UNIX_SOURCES)
LIBC_EXTENSION_ASM_SOURCES := $(LIBC_UNIX_ASM_SOURCES)
LIBC_HAS_UNIX_SYSCALLS := 1
LIBC_INSTALL_POSIX_HEADERS := 1
LIBC_PLATFORM_CPPFLAGS := -D__ALEF_PLATFORM_UNIX__=1 -D_XOPEN_SOURCE=700
LIBC_EXTRA_CPPFLAGS += $(LIBC_PLATFORM_CPPFLAGS)
# generated code must not assume the host's libc (exit() intrinsic, dynamic stdout)
LIBC_CFLAGS += -fstaticlibc
