# The sources of alef/libc, divided by what they need from the environment
# (book, Chapter 12.4). alef/libc takes musl as its reference design.
#
#   LIBC_CORE_SOURCES   the portable core: no system calls, no allocator,
#                       nothing outside itself. Built for every platform.
#   LIBC_NOOS_SOURCES   the rest of ISO C99 on a platform with no operating
#                       system (cpm, bare), over the platform's hooks.
#   LIBC_UNIX_SOURCES   everything that needs a Unix kernel; becomes
#   LIBC_UNIX_ASM_SOURCES libposix.a, built only by the unix platform.
#
# Every list serves every architecture and every data model whose widths are
# in {8,16,32,64} (CHAR_BIT is always 8). A source admitted to the core must
# be correct under all of them: no fixed machine-word width, no byte-order
# assumption, no instruction, no system call. A new architecture adds
# config/<arch>.mk and arch/<arch>/; these lists are never forked per CPU or
# per operating system.
#
# A source enters a list only after alefc compiles it and the tests run it;
# when a source does not compile, the compiler is fixed, not the source.
# Public ISO C99 surface.  POSIX headers (unistd.h, pthread.h, sys/*, ...)
# are installed only by a platform that explicitly requests them.
LIBC_C99_HEADERS := assert.h complex.h ctype.h errno.h features.h fenv.h float.h \
	inttypes.h iso646.h limits.h locale.h math.h setjmp.h signal.h \
	stdarg.h stdbool.h stddef.h stdint.h stdio.h stdlib.h string.h \
	tgmath.h time.h wchar.h wctype.h \
	alloca.h strings.h
# (alloca.h and strings.h: what stdlib.h and string.h include in the
# default _BSD_SOURCE mode)

LIBC_CORE_SOURCES := \
	thread/alef_atomic.c \
	stdlib/alef_int128.c \
	string/strlen.c \
	string/memcmp.c \
	string/strcmp.c \
	string/strncmp.c \
	string/memcpy.c \
	string/memset.c \
	string/memchr.c \
	string/strspn.c \
	stdlib/abs.c \
	stdlib/labs.c \
	stdlib/llabs.c \
	stdlib/atoi.c \
	stdlib/atol.c \
	stdlib/atoll.c

# The ISO C99 library on a platform with no operating system (cpm, bare):
# everything above, plus the parts of C99 that need an environment, over
# the platform's own few hooks (platforms/noos/: the console, the end of
# the program, the one thread's descriptor) and the allocator of the Alef
# runtime (runtime/alef/heap.c: malloc/free/calloc/realloc). Not here: malloc, exit/_Exit/
# abort (platforms/noos/exit.c), stdin/stdout/stderr (platforms/noos/:
# locked from the start), setjmp (per processor), time.
LIBC_NOOS_SOURCES := \
	ctype/ctype_b_loc.c \
	ctype/ctype_get_mb_cur_max.c \
	ctype/ctype_tolower_loc.c \
	ctype/ctype_toupper_loc.c \
	ctype/isalnum.c \
	ctype/isalpha.c \
	ctype/isascii.c \
	ctype/isblank.c \
	ctype/iscntrl.c \
	ctype/isdigit.c \
	ctype/isgraph.c \
	ctype/islower.c \
	ctype/isprint.c \
	ctype/ispunct.c \
	ctype/isspace.c \
	ctype/isupper.c \
	ctype/iswalnum.c \
	ctype/iswalpha.c \
	ctype/iswblank.c \
	ctype/iswcntrl.c \
	ctype/iswctype.c \
	ctype/iswdigit.c \
	ctype/iswgraph.c \
	ctype/iswlower.c \
	ctype/iswprint.c \
	ctype/iswpunct.c \
	ctype/iswspace.c \
	ctype/iswupper.c \
	ctype/iswxdigit.c \
	ctype/isxdigit.c \
	ctype/toascii.c \
	ctype/tolower.c \
	ctype/toupper.c \
	ctype/towctrans.c \
	ctype/wcswidth.c \
	ctype/wctrans.c \
	ctype/wcwidth.c \
	env/clearenv.c \
	env/environ.c \
	env/getenv.c \
	env/putenv.c \
	env/secure_getenv.c \
	env/setenv.c \
	env/unsetenv.c \
	errno/errno_location.c \
	errno/strerror.c \
	exit/abort_lock.c \
	exit/assert.c \
	exit/at_quick_exit.c \
	exit/atexit.c \
	exit/quick_exit.c \
	internal/floatscan.c \
	internal/intscan.c \
	internal/libc.c \
	internal/shgetc.c \
	internal/syscall_ret.c \
	internal/version.c \
	locale/bind_textdomain_codeset.c \
	locale/c_locale.c \
	locale/catclose.c \
	locale/catgets.c \
	locale/catopen.c \
	locale/dcngettext.c \
	locale/duplocale.c \
	locale/freelocale.c \
	locale/iconv.c \
	locale/iconv_close.c \
	locale/langinfo.c \
	locale/lctrans.c \
	locale/locale_map.c \
	locale/localeconv.c \
	locale/mo_lookup.c \
	locale/newlocale.c \
	locale/pleval.c \
	locale/setlocale.c \
	locale/strcoll.c \
	locale/strfmon.c \
	locale/strtod_l.c \
	locale/strxfrm.c \
	locale/textdomain.c \
	locale/uselocale.c \
	locale/wcscoll.c \
	locale/wcsxfrm.c \
	multibyte/btowc.c \
	multibyte/c16rtomb.c \
	multibyte/c32rtomb.c \
	multibyte/internal.c \
	multibyte/mblen.c \
	multibyte/mbrlen.c \
	multibyte/mbrtoc16.c \
	multibyte/mbrtoc32.c \
	multibyte/mbrtowc.c \
	multibyte/mbsinit.c \
	multibyte/mbsnrtowcs.c \
	multibyte/mbsrtowcs.c \
	multibyte/mbstowcs.c \
	multibyte/mbtowc.c \
	multibyte/wcrtomb.c \
	multibyte/wcsnrtombs.c \
	multibyte/wcsrtombs.c \
	multibyte/wcstombs.c \
	multibyte/wctob.c \
	multibyte/wctomb.c \
	prng/drand48.c \
	prng/lcong48.c \
	prng/lrand48.c \
	prng/mrand48.c \
	prng/rand.c \
	prng/rand48_step.c \
	prng/rand_r.c \
	prng/random.c \
	prng/seed48.c \
	prng/seed48_internal.c \
	prng/srand48.c \
	stdio/asprintf.c \
	stdio/clearerr.c \
	stdio/dprintf.c \
	stdio/ext.c \
	stdio/ext2.c \
	stdio/fclose.c \
	stdio/fclose_ca.c \
	stdio/feof.c \
	stdio/ferror.c \
	stdio/fflush.c \
	stdio/fgetc.c \
	stdio/fgetln.c \
	stdio/fgetpos.c \
	stdio/fgets.c \
	stdio/fgetwc.c \
	stdio/fgetws.c \
	stdio/fileno.c \
	stdio/flockfile.c \
	stdio/fmemopen.c \
	stdio/fmodeflags.c \
	stdio/fopencookie.c \
	stdio/fprintf.c \
	stdio/fputc.c \
	stdio/fputs.c \
	stdio/fputwc.c \
	stdio/fputws.c \
	stdio/fread.c \
	stdio/fscanf.c \
	stdio/fseek.c \
	stdio/fsetpos.c \
	stdio/ftell.c \
	stdio/ftrylockfile.c \
	stdio/funlockfile.c \
	stdio/fwide.c \
	stdio/fwprintf.c \
	stdio/fwrite.c \
	stdio/fwscanf.c \
	stdio/getc.c \
	stdio/getc_unlocked.c \
	stdio/getchar.c \
	stdio/getchar_unlocked.c \
	stdio/getdelim.c \
	stdio/getline.c \
	stdio/gets.c \
	stdio/getw.c \
	stdio/getwc.c \
	stdio/getwchar.c \
	stdio/ofl.c \
	stdio/ofl_add.c \
	stdio/open_memstream.c \
	stdio/open_wmemstream.c \
	stdio/overflow.c \
	stdio/perror.c \
	stdio/printf.c \
	stdio/putc.c \
	stdio/putc_unlocked.c \
	stdio/putchar.c \
	stdio/putchar_unlocked.c \
	stdio/puts.c \
	stdio/putw.c \
	stdio/putwc.c \
	stdio/putwchar.c \
	stdio/rewind.c \
	stdio/scanf.c \
	stdio/setbuf.c \
	stdio/setbuffer.c \
	stdio/setlinebuf.c \
	stdio/setvbuf.c \
	stdio/snprintf.c \
	stdio/sprintf.c \
	stdio/sscanf.c \
	stdio/stdio_exit.c \
	stdio/swprintf.c \
	stdio/swscanf.c \
	stdio/toread.c \
	stdio/towrite.c \
	stdio/uflow.c \
	stdio/ungetc.c \
	stdio/ungetwc.c \
	stdio/vasprintf.c \
	stdio/vdprintf.c \
	stdio/vfprintf.c \
	stdio/fmt_fp.c \
	stdio/scanf_fp.c \
	stdio/vfscanf.c \
	stdio/vfwprintf.c \
	stdio/vfwscanf.c \
	stdio/vprintf.c \
	stdio/vscanf.c \
	stdio/vsnprintf.c \
	stdio/vsprintf.c \
	stdio/vsscanf.c \
	stdio/vswprintf.c \
	stdio/vswscanf.c \
	stdio/vwprintf.c \
	stdio/vwscanf.c \
	stdio/wprintf.c \
	stdio/wscanf.c \
	stdlib/atof.c \
	stdlib/bsearch.c \
	stdlib/div.c \
	stdlib/ecvt.c \
	stdlib/fcvt.c \
	stdlib/gcvt.c \
	stdlib/imaxabs.c \
	stdlib/imaxdiv.c \
	stdlib/ldiv.c \
	stdlib/lldiv.c \
	stdlib/qsort.c \
	stdlib/qsort_nr.c \
	stdlib/strtod.c \
	stdlib/strtol.c \
	stdlib/wcstod.c \
	stdlib/wcstol.c \
	string/bcmp.c \
	string/bcopy.c \
	string/bzero.c \
	string/explicit_bzero.c \
	string/index.c \
	string/memccpy.c \
	string/memmem.c \
	string/memmove.c \
	string/mempcpy.c \
	string/memrchr.c \
	string/rindex.c \
	string/stpcpy.c \
	string/stpncpy.c \
	string/strcasecmp.c \
	string/strcasestr.c \
	string/strcat.c \
	string/strchr.c \
	string/strchrnul.c \
	string/strcpy.c \
	string/strcspn.c \
	string/strdup.c \
	string/strerror_r.c \
	string/strlcat.c \
	string/strlcpy.c \
	string/strncasecmp.c \
	string/strncat.c \
	string/strncpy.c \
	string/strndup.c \
	string/strnlen.c \
	string/strpbrk.c \
	string/strrchr.c \
	string/strsep.c \
	string/strsignal.c \
	string/strstr.c \
	string/strtok.c \
	string/strtok_r.c \
	string/strverscmp.c \
	string/swab.c \
	string/wcpcpy.c \
	string/wcpncpy.c \
	string/wcscasecmp.c \
	string/wcscasecmp_l.c \
	string/wcscat.c \
	string/wcschr.c \
	string/wcscmp.c \
	string/wcscpy.c \
	string/wcscspn.c \
	string/wcsdup.c \
	string/wcslen.c \
	string/wcsncasecmp.c \
	string/wcsncasecmp_l.c \
	string/wcsncat.c \
	string/wcsncmp.c \
	string/wcsncpy.c \
	string/wcsnlen.c \
	string/wcspbrk.c \
	string/wcsrchr.c \
	string/wcsspn.c \
	string/wcsstr.c \
	string/wcstok.c \
	string/wcswcs.c \
	string/wmemchr.c \
	string/wmemcmp.c \
	string/wmemcpy.c \
	string/wmemmove.c \
	string/wmemset.c

# The math stdio and stdlib call into (printf's %f/%e/%g, strtod); the
# locks are the platform's (platforms/noos/lock.c):
LIBC_NOOS_THREAD_SOURCES :=
LIBC_NOOS_SOURCES += $(LIBC_NOOS_THREAD_SOURCES)
LIBC_NOOS_MATH_SOURCES := math/frexpl.c math/scalbn.c math/copysignl.c math/fmodl.c math/fabsl.c math/scalbnl.c math/frexp.c math/copysign.c math/fmod.c math/fabs.c
LIBC_NOOS_SOURCES += $(LIBC_NOOS_MATH_SOURCES)

# Everything else, for a Unix platform: POSIX (system calls,
# files, processes, sockets, users, terminals, regex, search, threads, ...) and
# the ISO C99 parts that need an operating system (stdio, malloc, exit, time,
# signal, locale, environment, errno, ...). Each file is compiled by alefc; the
# `.s` files (system call stubs, clone, setjmp, ...) by alef-as. They go into
# libposix.a, built only by a Unix platform - never into the OS-independent
# libc.a. A src/<dir>/x86_64/ file replaces the generic one of the same name.
LIBC_UNIX_SOURCES := \
	malloc/mallocng/aligned_alloc.c malloc/mallocng/donate.c malloc/mallocng/free.c malloc/mallocng/malloc.c malloc/mallocng/malloc_usable_size.c malloc/mallocng/realloc.c \
	aio/aio.c aio/aio_suspend.c aio/lio_listio.c complex/cabs.c \
	complex/cabsf.c complex/cabsl.c complex/cacos.c complex/cacosf.c \
	complex/cacosh.c complex/cacoshf.c complex/cacoshl.c complex/cacosl.c \
	complex/carg.c complex/cargf.c complex/cargl.c complex/casin.c \
	complex/casinf.c complex/casinh.c complex/casinhf.c complex/casinhl.c \
	complex/casinl.c complex/catan.c complex/catanf.c complex/catanh.c \
	complex/catanhf.c complex/catanhl.c complex/catanl.c complex/ccos.c \
	complex/ccosf.c complex/ccosh.c complex/ccoshf.c complex/ccoshl.c \
	complex/ccosl.c complex/cexp.c complex/cexp_internal.c complex/cexpf.c \
	complex/cexpf_internal.c complex/cexpl.c complex/cimag.c complex/cimagf.c \
	complex/cimagl.c complex/clog.c complex/clogf.c complex/clogl.c \
	complex/conj.c complex/conjf.c complex/conjl.c complex/cpow.c \
	complex/cpowf.c complex/cpowl.c complex/cproj.c complex/cprojf.c \
	complex/cprojl.c complex/creal.c complex/crealf.c complex/creall.c \
	complex/csin.c complex/csinf.c complex/csinh.c complex/csinhf.c \
	complex/csinhl.c complex/csinl.c complex/csqrt.c complex/csqrtf.c \
	complex/csqrtl.c complex/ctan.c complex/ctanf.c complex/ctanh.c \
	complex/ctanhf.c complex/ctanhl.c complex/ctanl.c conf/confstr.c \
	conf/fpathconf.c conf/legacy.c conf/pathconf.c conf/sysconf.c \
	crypt/crypt.c crypt/crypt_blowfish.c crypt/crypt_des.c crypt/crypt_md5.c \
	crypt/crypt_r.c crypt/crypt_sha256.c crypt/crypt_sha512.c crypt/encrypt.c \
	ctype/ctype_b_loc.c ctype/ctype_get_mb_cur_max.c ctype/ctype_tolower_loc.c \
	ctype/ctype_toupper_loc.c ctype/isalnum.c ctype/isalpha.c ctype/isascii.c \
	ctype/isblank.c ctype/iscntrl.c ctype/isdigit.c ctype/isgraph.c \
	ctype/islower.c ctype/isprint.c ctype/ispunct.c ctype/isspace.c \
	ctype/isupper.c ctype/iswalnum.c ctype/iswalpha.c ctype/iswblank.c \
	ctype/iswcntrl.c ctype/iswctype.c ctype/iswdigit.c ctype/iswgraph.c \
	ctype/iswlower.c ctype/iswprint.c ctype/iswpunct.c ctype/iswspace.c \
	ctype/iswupper.c ctype/iswxdigit.c ctype/isxdigit.c ctype/toascii.c \
	ctype/tolower.c ctype/toupper.c ctype/towctrans.c ctype/wcswidth.c \
	ctype/wctrans.c ctype/wcwidth.c dirent/alphasort.c dirent/closedir.c \
	dirent/dirfd.c dirent/fdopendir.c dirent/opendir.c dirent/posix_getdents.c \
	dirent/readdir.c dirent/readdir_r.c dirent/rewinddir.c dirent/scandir.c \
	dirent/seekdir.c dirent/telldir.c dirent/versionsort.c env/clearenv.c \
	env/environ.c env/getenv.c env/init_tls.c env/libc_start_main.c \
	env/putenv.c env/reset_tls.c env/secure_getenv.c env/setenv.c \
	env/stack_chk_fail.c env/unsetenv.c errno/errno_location.c \
	errno/strerror.c exit/abort.c exit/abort_lock.c exit/assert.c \
	exit/at_quick_exit.c exit/atexit.c exit/exit.c exit/exit_internal.c \
	exit/quick_exit.c fcntl/creat.c fcntl/fcntl.c fcntl/open.c fcntl/openat.c \
	fcntl/posix_fadvise.c fcntl/posix_fallocate.c fenv/fegetexceptflag.c \
	fenv/feholdexcept.c fenv/fesetexceptflag.c fenv/fesetround.c \
	fenv/feupdateenv.c fenv/flt_rounds.c internal/defsysinfo.c \
	internal/emulate_wait4.c internal/floatscan.c internal/intscan.c \
	internal/libc.c internal/procfdname.c internal/shgetc.c \
	internal/syscall_ret.c internal/vdso.c internal/version.c ipc/ftok.c \
	ipc/msgctl.c ipc/msgget.c ipc/msgrcv.c ipc/msgsnd.c ipc/semctl.c \
	ipc/semget.c ipc/semop.c ipc/semtimedop.c ipc/shmat.c ipc/shmctl.c \
	ipc/shmdt.c ipc/shmget.c ldso/dl_iterate_phdr.c ldso/dladdr.c \
	ldso/dlclose.c ldso/dlerror.c ldso/dlinfo.c ldso/dlopen.c \
	ldso/dlsym_internal.c legacy/cuserid.c legacy/daemon.c legacy/err.c \
	legacy/euidaccess.c legacy/ftw.c legacy/futimes.c legacy/getdtablesize.c \
	legacy/getloadavg.c legacy/getpagesize.c legacy/getpass.c \
	legacy/getusershell.c legacy/isastream.c legacy/lutimes.c legacy/ulimit.c \
	legacy/utmpx.c legacy/valloc.c linux/adjtime.c linux/adjtimex.c \
	linux/arch_prctl.c linux/brk.c linux/cache.c linux/cap.c linux/chroot.c \
	linux/clock_adjtime.c linux/clone.c linux/copy_file_range.c linux/epoll.c \
	linux/eventfd.c linux/fallocate.c linux/fanotify.c linux/flock.c \
	linux/getdents.c linux/getrandom.c linux/gettid.c linux/inotify.c \
	linux/ioperm.c linux/iopl.c linux/klogctl.c linux/membarrier.c \
	linux/memfd_create.c linux/mlock2.c linux/module.c linux/mount.c \
	linux/name_to_handle_at.c linux/open_by_handle_at.c linux/personality.c \
	linux/pivot_root.c linux/prctl.c linux/preadv2.c linux/prlimit.c \
	linux/process_vm.c linux/ptrace.c linux/pwritev2.c linux/quotactl.c \
	linux/readahead.c linux/reboot.c linux/remap_file_pages.c \
	linux/renameat2.c linux/sbrk.c linux/sendfile.c linux/setfsgid.c \
	linux/setfsuid.c linux/setgroups.c linux/sethostname.c linux/setns.c \
	linux/settimeofday.c linux/signalfd.c linux/splice.c linux/statx.c \
	linux/stime.c linux/swap.c linux/sync_file_range.c linux/syncfs.c \
	linux/sysinfo.c linux/tee.c linux/timerfd.c linux/unshare.c linux/utimes.c \
	linux/vhangup.c linux/vmsplice.c linux/wait3.c linux/wait4.c linux/xattr.c \
	locale/bind_textdomain_codeset.c locale/c_locale.c locale/catclose.c \
	locale/catgets.c locale/catopen.c locale/dcngettext.c locale/duplocale.c \
	locale/freelocale.c locale/iconv.c locale/iconv_close.c locale/langinfo.c \
	locale/lctrans.c locale/locale_map.c locale/localeconv.c \
	locale/mo_lookup.c locale/newlocale.c locale/pleval.c locale/setlocale.c \
	locale/strcoll.c locale/strfmon.c locale/strtod_l.c locale/strxfrm.c \
	locale/textdomain.c locale/uselocale.c locale/wcscoll.c locale/wcsxfrm.c \
	malloc/calloc.c malloc/free.c malloc/libc_calloc.c malloc/lite_malloc.c \
	malloc/memalign.c malloc/posix_memalign.c malloc/realloc.c \
	malloc/reallocarray.c malloc/replaced.c math/acos.c math/acosf.c \
	math/acosh.c math/acoshf.c math/acoshl.c math/asin.c math/asinf.c \
	math/asinh.c math/asinhf.c math/asinhl.c math/atan.c math/atan2.c \
	math/atan2f.c math/atanf.c math/atanh.c math/atanhf.c math/atanhl.c \
	math/cbrt.c math/cbrtf.c math/cbrtl.c math/ceil.c math/ceilf.c \
	math/copysign.c math/copysignf.c math/copysignl.c math/cos.c \
	math/cos_internal.c math/cosdf.c math/cosf.c math/cosh.c math/coshf.c \
	math/coshl.c math/cosl.c math/cosl_internal.c math/erf.c math/erff.c \
	math/erfl.c math/exp.c math/exp10.c math/exp10f.c math/exp10l.c \
	math/exp2.c math/exp2f.c math/exp2f_data.c math/exp_data.c math/expf.c \
	math/expm1.c math/expm1f.c math/expo2.c math/expo2f.c math/x86_64/fabs.c \
	math/x86_64/fabsf.c math/x86_64/fabsl.c math/fdim.c math/fdimf.c \
	math/fdiml.c math/finite.c math/finitef.c math/floor.c math/floorf.c \
	math/x86_64/fma.c math/x86_64/fmaf.c math/fmal.c math/fmax.c math/fmaxf.c \
	math/fmaxl.c math/fmin.c math/fminf.c math/fminl.c math/fmod.c \
	math/fmodf.c math/x86_64/fmodl.c math/fpclassify.c math/fpclassifyf.c \
	math/fpclassifyl.c math/frexp.c math/frexpf.c math/frexpl.c math/hypot.c \
	math/hypotf.c math/hypotl.c math/ilogb.c math/ilogbf.c math/ilogbl.c \
	math/j0.c math/j0f.c math/j1.c math/j1f.c math/jn.c math/jnf.c \
	math/ldexp.c math/ldexpf.c math/ldexpl.c math/lgamma.c math/lgamma_r.c \
	math/lgammaf.c math/lgammaf_r.c math/lgammal.c math/x86_64/llrint.c \
	math/x86_64/llrintf.c math/x86_64/llrintl.c math/llround.c math/llroundf.c \
	math/llroundl.c math/log.c math/log10.c math/log10f.c math/log1p.c \
	math/log1pf.c math/log2.c math/log2_data.c math/log2f.c math/log2f_data.c \
	math/log_data.c math/logb.c math/logbf.c math/logbl.c math/logf.c \
	math/logf_data.c math/x86_64/lrint.c math/x86_64/lrintf.c \
	math/x86_64/lrintl.c math/lround.c math/lroundf.c math/lroundl.c \
	math/math_divzero.c math/math_divzerof.c math/math_invalid.c \
	math/math_invalidf.c math/math_invalidl.c math/math_oflow.c \
	math/math_oflowf.c math/math_uflow.c math/math_uflowf.c math/math_xflow.c \
	math/math_xflowf.c math/modf.c math/modff.c math/modfl.c math/nan.c \
	math/nanf.c math/nanl.c math/nearbyint.c math/nearbyintf.c \
	math/nearbyintl.c math/nextafter.c math/nextafterf.c math/nextafterl.c \
	math/nexttoward.c math/nexttowardf.c math/nexttowardl.c math/polevll.c \
	math/pow.c math/pow_data.c math/powf.c math/powf_data.c math/powl.c \
	math/rem_pio2.c math/rem_pio2_large.c math/rem_pio2f.c math/rem_pio2l.c \
	math/remainder.c math/remainderf.c math/x86_64/remainderl.c math/remquo.c \
	math/remquof.c math/x86_64/remquol.c math/rint.c math/rintf.c \
	math/x86_64/rintl.c math/round.c math/roundf.c math/roundl.c math/scalb.c \
	math/scalbf.c math/scalbln.c math/scalblnf.c math/scalblnl.c math/scalbn.c \
	math/scalbnf.c math/scalbnl.c math/signbit.c math/signbitf.c \
	math/signbitl.c math/signgam.c math/significand.c math/significandf.c \
	math/sin.c math/sin_internal.c math/sincos.c math/sincosf.c math/sincosl.c \
	math/sindf.c math/sinf.c math/sinh.c math/sinhf.c math/sinhl.c math/sinl.c \
	math/sinl_internal.c math/x86_64/sqrt.c math/sqrt_data.c \
	math/x86_64/sqrtf.c math/x86_64/sqrtl.c math/tan.c math/tan_internal.c \
	math/tandf.c math/tanf.c math/tanh.c math/tanhf.c math/tanhl.c math/tanl.c \
	math/tanl_internal.c math/tgamma.c math/tgammaf.c math/tgammal.c \
	math/trunc.c math/truncf.c misc/a64l.c misc/basename.c misc/dirname.c \
	misc/ffs.c misc/ffsl.c misc/ffsll.c misc/fmtmsg.c misc/forkpty.c \
	misc/get_current_dir_name.c misc/getauxval.c misc/getdomainname.c \
	misc/getentropy.c misc/gethostid.c misc/getopt.c misc/getopt_long.c \
	misc/getpriority.c misc/getresgid.c misc/getresuid.c misc/getrlimit.c \
	misc/getrusage.c misc/getsubopt.c misc/initgroups.c misc/ioctl.c \
	misc/issetugid.c misc/lockf.c misc/login_tty.c misc/mntent.c misc/nftw.c \
	misc/openpty.c misc/ptsname.c misc/pty.c misc/realpath.c \
	misc/setdomainname.c misc/setpriority.c misc/setrlimit.c misc/syscall.c \
	misc/syslog.c misc/uname.c misc/wordexp.c mman/madvise.c mman/mincore.c \
	mman/mlock.c mman/mlockall.c mman/mmap.c mman/mprotect.c mman/mremap.c \
	mman/msync.c mman/munlock.c mman/munlockall.c mman/munmap.c \
	mman/posix_madvise.c mman/shm_open.c mq/mq_close.c mq/mq_getattr.c \
	mq/mq_notify.c mq/mq_open.c mq/mq_receive.c mq/mq_send.c mq/mq_setattr.c \
	mq/mq_timedreceive.c mq/mq_timedsend.c mq/mq_unlink.c multibyte/btowc.c \
	multibyte/c16rtomb.c multibyte/c32rtomb.c multibyte/internal.c \
	multibyte/mblen.c multibyte/mbrlen.c multibyte/mbrtoc16.c \
	multibyte/mbrtoc32.c multibyte/mbrtowc.c multibyte/mbsinit.c \
	multibyte/mbsnrtowcs.c multibyte/mbsrtowcs.c multibyte/mbstowcs.c \
	multibyte/mbtowc.c multibyte/wcrtomb.c multibyte/wcsnrtombs.c \
	multibyte/wcsrtombs.c multibyte/wcstombs.c multibyte/wctob.c \
	multibyte/wctomb.c network/accept.c network/accept4.c network/bind.c \
	network/connect.c network/dn_comp.c network/dn_expand.c \
	network/dn_skipname.c network/dns_parse.c network/ent.c network/ether.c \
	network/freeaddrinfo.c network/gai_strerror.c network/getaddrinfo.c \
	network/gethostbyaddr.c network/gethostbyaddr_r.c network/gethostbyname.c \
	network/gethostbyname2.c network/gethostbyname2_r.c \
	network/gethostbyname_r.c network/getifaddrs.c network/getnameinfo.c \
	network/getpeername.c network/getservbyname.c network/getservbyname_r.c \
	network/getservbyport.c network/getservbyport_r.c network/getsockname.c \
	network/getsockopt.c network/h_errno.c network/herror.c \
	network/hstrerror.c network/htonl.c network/htons.c \
	network/if_freenameindex.c network/if_indextoname.c network/if_nameindex.c \
	network/if_nametoindex.c network/in6addr_any.c network/in6addr_loopback.c \
	network/inet_addr.c network/inet_aton.c network/inet_legacy.c \
	network/inet_ntoa.c network/inet_ntop.c network/inet_pton.c \
	network/listen.c network/lookup_ipliteral.c network/lookup_name.c \
	network/lookup_serv.c network/netlink.c network/netname.c \
	network/ns_parse.c network/ntohl.c network/ntohs.c network/proto.c \
	network/recv.c network/recvfrom.c network/recvmmsg.c network/recvmsg.c \
	network/res_init.c network/res_mkquery.c network/res_msend.c \
	network/res_query.c network/res_querydomain.c network/res_send.c \
	network/res_state.c network/resolvconf.c network/send.c network/sendmmsg.c \
	network/sendmsg.c network/sendto.c network/serv.c network/setsockopt.c \
	network/shutdown.c network/sockatmark.c network/socket.c \
	network/socketpair.c passwd/fgetgrent.c passwd/fgetpwent.c \
	passwd/fgetspent.c passwd/getgr_a.c passwd/getgr_r.c passwd/getgrent.c \
	passwd/getgrent_a.c passwd/getgrouplist.c passwd/getpw_a.c \
	passwd/getpw_r.c passwd/getpwent.c passwd/getpwent_a.c passwd/getspent.c \
	passwd/getspnam.c passwd/getspnam_r.c passwd/lckpwdf.c passwd/nscd_query.c \
	passwd/putgrent.c passwd/putpwent.c passwd/putspent.c prng/drand48.c \
	prng/lcong48.c prng/lrand48.c prng/mrand48.c prng/rand.c \
	prng/rand48_step.c prng/rand_r.c prng/random.c prng/seed48.c \
	prng/seed48_internal.c prng/srand48.c process/execl.c process/execle.c \
	process/execlp.c process/execv.c process/execve.c process/execvp.c \
	process/fexecve.c process/fork.c process/fork_internal.c \
	process/posix_spawn.c process/posix_spawn_file_actions_addchdir.c \
	process/posix_spawn_file_actions_addclose.c \
	process/posix_spawn_file_actions_adddup2.c \
	process/posix_spawn_file_actions_addfchdir.c \
	process/posix_spawn_file_actions_addopen.c \
	process/posix_spawn_file_actions_destroy.c \
	process/posix_spawn_file_actions_init.c process/posix_spawnattr_destroy.c \
	process/posix_spawnattr_getflags.c process/posix_spawnattr_getpgroup.c \
	process/posix_spawnattr_getsigdefault.c \
	process/posix_spawnattr_getsigmask.c process/posix_spawnattr_init.c \
	process/posix_spawnattr_sched.c process/posix_spawnattr_setflags.c \
	process/posix_spawnattr_setpgroup.c \
	process/posix_spawnattr_setsigdefault.c \
	process/posix_spawnattr_setsigmask.c process/posix_spawnp.c \
	process/system.c process/wait.c process/waitid.c process/waitpid.c \
	regex/fnmatch.c regex/glob.c regex/regcomp.c regex/regerror.c \
	regex/regexec.c regex/tre-mem.c sched/affinity.c sched/sched_cpucount.c \
	sched/sched_get_priority_max.c sched/sched_getcpu.c sched/sched_getparam.c \
	sched/sched_getscheduler.c sched/sched_rr_get_interval.c \
	sched/sched_setparam.c sched/sched_setscheduler.c sched/sched_yield.c \
	search/hsearch.c search/insque.c search/lsearch.c search/tdelete.c \
	search/tdestroy.c search/tfind.c search/tsearch.c search/twalk.c \
	select/poll.c select/ppoll.c select/pselect.c select/select.c \
	signal/x86_64/makecontext.c \
	signal/block.c signal/getitimer.c signal/kill.c signal/killpg.c \
	signal/psiginfo.c signal/psignal.c signal/raise.c signal/setitimer.c \
	signal/sigaction.c signal/sigaddset.c signal/sigaltstack.c \
	signal/sigandset.c signal/sigdelset.c signal/sigemptyset.c \
	signal/sigfillset.c signal/sighold.c signal/sigignore.c \
	signal/siginterrupt.c signal/sigisemptyset.c signal/sigismember.c \
	signal/siglongjmp.c signal/signal.c signal/sigorset.c signal/sigpause.c \
	signal/sigpending.c signal/sigprocmask.c signal/sigqueue.c \
	signal/sigrelse.c signal/sigrtmax.c signal/sigrtmin.c signal/sigset.c \
	signal/sigsetjmp_tail.c signal/sigsuspend.c signal/sigtimedwait.c \
	signal/sigwait.c signal/sigwaitinfo.c stat/chmod.c stat/fchmod.c \
	stat/fchmodat.c stat/fstat.c stat/fstatat.c stat/futimens.c \
	stat/futimesat.c stat/lchmod.c stat/lstat.c stat/mkdir.c stat/mkdirat.c \
	stat/mkfifo.c stat/mkfifoat.c stat/mknod.c stat/mknodat.c stat/stat.c \
	stat/statvfs.c stat/umask.c stat/utimensat.c stat/xstat.c stdio/asprintf.c \
	stdio/clearerr.c stdio/dprintf.c stdio/ext.c stdio/ext2.c stdio/fclose.c \
	stdio/fclose_ca.c stdio/fdopen.c stdio/feof.c stdio/ferror.c \
	stdio/fflush.c stdio/fgetc.c stdio/fgetln.c stdio/fgetpos.c stdio/fgets.c \
	stdio/fgetwc.c stdio/fgetws.c stdio/fileno.c stdio/flockfile.c \
	stdio/fmemopen.c stdio/fmodeflags.c stdio/fopen.c stdio/fopen_rb_ca.c \
	stdio/fopencookie.c stdio/fprintf.c stdio/fputc.c stdio/fputs.c \
	stdio/fputwc.c stdio/fputws.c stdio/fread.c stdio/freopen.c stdio/fscanf.c \
	stdio/fseek.c stdio/fsetpos.c stdio/ftell.c stdio/ftrylockfile.c \
	stdio/funlockfile.c stdio/fwide.c stdio/fwprintf.c stdio/fwrite.c \
	stdio/fwscanf.c stdio/getc.c stdio/getc_unlocked.c stdio/getchar.c \
	stdio/getchar_unlocked.c stdio/getdelim.c stdio/getline.c stdio/gets.c \
	stdio/getw.c stdio/getwc.c stdio/getwchar.c stdio/lockfile.c stdio/ofl.c \
	stdio/ofl_add.c stdio/open_memstream.c stdio/open_wmemstream.c \
	stdio/overflow.c stdio/pclose.c stdio/perror.c stdio/popen.c \
	stdio/printf.c stdio/putc.c stdio/putc_unlocked.c stdio/putchar.c \
	stdio/putchar_unlocked.c stdio/puts.c stdio/putw.c stdio/putwc.c \
	stdio/putwchar.c stdio/remove.c stdio/rename.c stdio/rewind.c \
	stdio/scanf.c stdio/setbuf.c stdio/setbuffer.c stdio/setlinebuf.c \
	stdio/setvbuf.c stdio/snprintf.c stdio/sprintf.c stdio/sscanf.c \
	stdio/stderr.c stdio/stdin.c stdio/stdio_close.c stdio/stdio_exit.c \
	stdio/stdio_read.c stdio/stdio_seek.c stdio/stdio_write.c stdio/stdout.c \
	stdio/stdout_write.c stdio/swprintf.c stdio/swscanf.c stdio/tempnam.c \
	stdio/tmpfile.c stdio/tmpnam.c stdio/toread.c stdio/towrite.c \
	stdio/uflow.c stdio/ungetc.c stdio/ungetwc.c stdio/vasprintf.c \
	stdio/vdprintf.c stdio/vfprintf.c stdio/fmt_fp.c stdio/vfscanf.c stdio/vfwprintf.c \
	stdio/vfwscanf.c stdio/vprintf.c stdio/vscanf.c stdio/vsnprintf.c \
	stdio/vsprintf.c stdio/vsscanf.c stdio/vswprintf.c stdio/vswscanf.c \
	stdio/vwprintf.c stdio/vwscanf.c stdio/wprintf.c stdio/wscanf.c \
	stdlib/atof.c stdlib/bsearch.c stdlib/div.c stdlib/ecvt.c stdlib/fcvt.c \
	stdlib/gcvt.c stdlib/imaxabs.c stdlib/imaxdiv.c stdlib/ldiv.c \
	stdlib/lldiv.c stdlib/qsort.c stdlib/qsort_nr.c stdlib/strtod.c \
	stdlib/strtol.c stdlib/wcstod.c stdlib/wcstol.c string/bcmp.c \
	string/bcopy.c string/bzero.c string/explicit_bzero.c string/index.c \
	string/memccpy.c string/memmem.c string/mempcpy.c string/memrchr.c \
	string/rindex.c string/stpcpy.c string/stpncpy.c string/strcasecmp.c \
	string/strcasestr.c string/strcat.c string/strchr.c string/strchrnul.c \
	string/strcpy.c string/strcspn.c string/strdup.c string/strerror_r.c \
	string/strlcat.c string/strlcpy.c string/strncasecmp.c string/strncat.c \
	string/strncpy.c string/strndup.c string/strnlen.c string/strpbrk.c \
	string/strrchr.c string/strsep.c string/strsignal.c string/strstr.c \
	string/strtok.c string/strtok_r.c string/strverscmp.c string/swab.c \
	string/wcpcpy.c string/wcpncpy.c string/wcscasecmp.c string/wcscasecmp_l.c \
	string/wcscat.c string/wcschr.c string/wcscmp.c string/wcscpy.c \
	string/wcscspn.c string/wcsdup.c string/wcslen.c string/wcsncasecmp.c \
	string/wcsncasecmp_l.c string/wcsncat.c string/wcsncmp.c string/wcsncpy.c \
	string/wcsnlen.c string/wcspbrk.c string/wcsrchr.c string/wcsspn.c \
	string/wcsstr.c string/wcstok.c string/wcswcs.c string/wmemchr.c \
	string/wmemcmp.c string/wmemcpy.c string/wmemmove.c string/wmemset.c \
	temp/mkdtemp.c temp/mkostemp.c temp/mkostemps.c temp/mkstemp.c \
	temp/mkstemps.c temp/mktemp.c temp/randname.c termios/cfgetospeed.c \
	termios/cfmakeraw.c termios/cfsetospeed.c termios/cfsetspeed.c \
	termios/tcdrain.c termios/tcflow.c termios/tcflush.c termios/tcgetattr.c \
	termios/tcgetsid.c termios/tcgetwinsize.c termios/tcsendbreak.c \
	termios/tcsetattr.c termios/tcsetwinsize.c thread/call_once.c \
	thread/cnd_broadcast.c thread/cnd_destroy.c thread/cnd_init.c \
	thread/cnd_signal.c thread/cnd_timedwait.c thread/cnd_wait.c \
	thread/default_attr.c thread/lock.c thread/lock_ptc.c thread/mtx_destroy.c \
	thread/mtx_init.c thread/mtx_lock.c thread/mtx_timedlock.c \
	thread/mtx_trylock.c thread/mtx_unlock.c thread/pthread_atfork.c \
	thread/pthread_attr_destroy.c thread/pthread_attr_get.c \
	thread/pthread_attr_init.c thread/pthread_attr_setdetachstate.c \
	thread/pthread_attr_setguardsize.c thread/pthread_attr_setinheritsched.c \
	thread/pthread_attr_setschedparam.c thread/pthread_attr_setschedpolicy.c \
	thread/pthread_attr_setscope.c thread/pthread_attr_setstack.c \
	thread/pthread_attr_setstacksize.c thread/pthread_barrier_destroy.c \
	thread/pthread_barrier_init.c thread/pthread_barrier_wait.c \
	thread/pthread_barrierattr_destroy.c thread/pthread_barrierattr_init.c \
	thread/pthread_barrierattr_setpshared.c thread/pthread_cancel.c \
	thread/pthread_cleanup_push.c thread/pthread_cond_broadcast.c \
	thread/pthread_cond_destroy.c thread/pthread_cond_init.c \
	thread/pthread_cond_signal.c thread/pthread_cond_timedwait.c \
	thread/pthread_cond_wait.c thread/pthread_condattr_destroy.c \
	thread/pthread_condattr_init.c thread/pthread_condattr_setclock.c \
	thread/pthread_condattr_setpshared.c thread/pthread_create.c \
	thread/alef_host_thread.c \
	thread/pthread_detach.c thread/pthread_equal.c thread/pthread_getattr_np.c \
	thread/pthread_getconcurrency.c thread/pthread_getcpuclockid.c \
	thread/pthread_getname_np.c thread/pthread_getschedparam.c \
	thread/pthread_getspecific.c thread/pthread_join.c \
	thread/pthread_key_create.c thread/pthread_kill.c \
	thread/pthread_mutex_consistent.c thread/pthread_mutex_destroy.c \
	thread/pthread_mutex_getprioceiling.c thread/pthread_mutex_init.c \
	thread/pthread_mutex_lock.c thread/pthread_mutex_setprioceiling.c \
	thread/pthread_mutex_timedlock.c thread/pthread_mutex_trylock.c \
	thread/pthread_mutex_unlock.c thread/pthread_mutexattr_destroy.c \
	thread/pthread_mutexattr_init.c thread/pthread_mutexattr_setprotocol.c \
	thread/pthread_mutexattr_setpshared.c thread/pthread_mutexattr_setrobust.c \
	thread/pthread_mutexattr_settype.c thread/pthread_once.c \
	thread/pthread_rwlock_destroy.c thread/pthread_rwlock_init.c \
	thread/pthread_rwlock_rdlock.c thread/pthread_rwlock_timedrdlock.c \
	thread/pthread_rwlock_timedwrlock.c thread/pthread_rwlock_tryrdlock.c \
	thread/pthread_rwlock_trywrlock.c thread/pthread_rwlock_unlock.c \
	thread/pthread_rwlock_wrlock.c thread/pthread_rwlockattr_destroy.c \
	thread/pthread_rwlockattr_init.c thread/pthread_rwlockattr_setpshared.c \
	thread/pthread_self.c thread/pthread_setattr_default_np.c \
	thread/pthread_setcancelstate.c thread/pthread_setcanceltype.c \
	thread/pthread_setconcurrency.c thread/pthread_setname_np.c \
	thread/pthread_setschedparam.c thread/pthread_setschedprio.c \
	thread/pthread_setspecific.c thread/pthread_sigmask.c \
	thread/pthread_spin_destroy.c thread/pthread_spin_init.c \
	thread/pthread_spin_lock.c thread/pthread_spin_trylock.c \
	thread/pthread_spin_unlock.c thread/pthread_testcancel.c \
	thread/sem_destroy.c thread/sem_getvalue.c thread/sem_init.c \
	thread/sem_open.c thread/sem_post.c thread/sem_timedwait.c \
	thread/sem_trywait.c thread/sem_unlink.c thread/sem_wait.c \
	thread/synccall.c thread/syscall_cp_internal.c thread/thrd_create.c \
	thread/thrd_exit.c thread/thrd_join.c thread/thrd_sleep.c \
	thread/thrd_yield.c thread/timedwait.c thread/tls.c thread/tls_get_addr.c \
	thread/tss_create.c thread/tss_delete.c thread/tss_set.c thread/vmlock.c \
	thread/wait.c time/asctime.c time/asctime_r.c time/clock.c \
	time/clock_getcpuclockid.c time/clock_getres.c time/clock_gettime.c \
	time/clock_nanosleep.c time/clock_settime.c time/ctime.c time/ctime_r.c \
	time/difftime.c time/ftime.c time/getdate.c time/gettimeofday.c \
	time/gmtime.c time/gmtime_r.c time/localtime.c time/localtime_r.c \
	time/map_file.c time/mktime.c time/month_to_secs.c time/nanosleep.c \
	time/secs_to_tm.c time/strftime.c time/strptime.c time/time.c \
	time/timegm.c time/timer_create.c time/timer_delete.c \
	time/timer_getoverrun.c time/timer_gettime.c time/timer_settime.c \
	time/times.c time/timespec_get.c time/tm_to_secs.c time/tz.c time/utc.c \
	time/utime.c time/wcsftime.c time/year_to_secs.c unistd/access.c \
	unistd/acct.c unistd/alarm.c unistd/chdir.c unistd/chown.c unistd/close.c \
	unistd/ctermid.c unistd/dup.c unistd/dup2.c unistd/dup3.c \
	unistd/exit_sys.c unistd/faccessat.c unistd/fchdir.c unistd/fchown.c \
	unistd/fchownat.c unistd/fdatasync.c unistd/fsync.c unistd/ftruncate.c \
	unistd/getcwd.c unistd/getegid.c unistd/geteuid.c unistd/getgid.c \
	unistd/getgroups.c unistd/gethostname.c unistd/getlogin.c \
	unistd/getlogin_r.c unistd/getpgid.c unistd/getpgrp.c unistd/getpid.c \
	unistd/getppid.c unistd/getsid.c unistd/getuid.c unistd/isatty.c \
	unistd/lchown.c unistd/link.c unistd/linkat.c unistd/lseek.c unistd/nice.c \
	unistd/pause.c unistd/pipe.c unistd/pipe2.c unistd/posix_close.c \
	unistd/pread.c unistd/preadv.c unistd/pwrite.c unistd/pwritev.c \
	unistd/read.c unistd/readlink.c unistd/readlinkat.c unistd/readv.c \
	unistd/renameat.c unistd/rmdir.c unistd/setegid.c unistd/seteuid.c \
	unistd/setgid.c unistd/setpgid.c unistd/setpgrp.c unistd/setregid.c \
	unistd/setresgid.c unistd/setresuid.c unistd/setreuid.c unistd/setsid.c \
	unistd/setuid.c unistd/setxid.c unistd/sleep.c unistd/symlink.c \
	unistd/symlinkat.c unistd/sync.c unistd/tcgetpgrp.c unistd/tcsetpgrp.c \
	unistd/truncate.c unistd/ttyname.c unistd/ttyname_r.c unistd/ualarm.c \
	unistd/unlink.c unistd/unlinkat.c unistd/usleep.c unistd/write.c \
	unistd/writev.c

LIBC_UNIX_ASM_SOURCES := \
	ldso/x86_64/dlsym.s \
	fenv/x86_64/fenv.s math/x86_64/acosl.s math/x86_64/asinl.s \
	math/x86_64/atan2l.s math/x86_64/atanl.s math/x86_64/ceill.s \
	math/x86_64/exp2l.s math/x86_64/expl.s math/x86_64/expm1l.s \
	math/x86_64/floorl.s math/x86_64/invtrigl.s math/x86_64/log10l.s \
	math/x86_64/log1pl.s math/x86_64/log2l.s math/x86_64/logl.s \
	math/x86_64/truncl.s process/x86_64/vfork.s setjmp/x86_64/longjmp.s \
	setjmp/x86_64/setjmp.s signal/x86_64/restore.s signal/x86_64/sigsetjmp.s \
	signal/x86_64/ucontext.s \
	string/x86_64/memmove.s thread/x86_64/clone.s \
	thread/x86_64/set_thread_area.s thread/x86_64/syscall_cp.s \
	thread/x86_64/unmapself.s

# alef/libc is always compiled against its own headers (libc/Makefile's
# LIBC_CPPFLAGS), never the host's. That is what makes atoi/atol/atoll safe
# in the core: this library's <ctype.h> expands isspace/isdigit to inline
# macros, where glibc's would call __ctype_b_loc().
