# No operating system.  The portable C99 archive must not acquire syscalls,
# file descriptors, processes, threads or a loader through this profile.
LIBC_PLATFORM_SOURCES :=
LIBC_PLATFORM_LIB :=
LIBC_PLATFORM_CPPFLAGS := -D__ALEF_PLATFORM_BARE__=1
LIBC_EXTRA_CPPFLAGS += $(LIBC_PLATFORM_CPPFLAGS)
# no system calls: the internal headers that name them find empty ones;
# and nothing from the host's /usr/include
LIBC_EXTRA_CPPFLAGS += -Iplatforms/noos/include -nostdinc
# the rest of C99 over the platform's console, exit and allocator - where
# the architecture's bare runtime provides them (config/<arch>.mk)
LIBC_NOOS := $(LIBC_NOOS_ON_BARE)
