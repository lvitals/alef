/*
 * alefc, compiling against the HOST's glibc headers (not the Alef libc):
 * glibc's <sys/cdefs.h> does
 *	#if !(defined __GNUC__ || defined __clang__ || defined __TINYC__)
 *	# define __attribute__(xyz)	(ignore)
 * which would erase every __attribute__((packed/aligned/...)) the
 * compiler understands. __TINYC__ is defined only while that one header
 * is read (its sole use of the macro), then removed again - nothing else
 * sees it. alef-cc adds this directory only when host headers are used.
 */
#define __TINYC__ 1
#include_next <sys/cdefs.h>
#undef __TINYC__
