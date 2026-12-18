/*
 * alefc, compiling against the HOST's glibc headers (not the Alef libc):
 * glibc's <sys/cdefs.h> erases __attribute__ for compilers it does not
 * recognize:
 *	#if !(defined __GNUC__ || defined __clang__ || defined __TINYC__)
 *	# define __attribute__(xyz)	(ignore)
 * (older releases, such as glibc 2.39, test only __GNUC__). That would
 * drop every __attribute__((packed/aligned/constructor/...)) this
 * compiler understands. alef-cc handles __attribute__ itself, so once
 * the header is read the macro is removed again: __attribute__ is the
 * keyword once more, whatever the glibc version. alef-cc adds this
 * directory only when host headers are used.
 */
#include_next <sys/cdefs.h>
#undef __attribute__
