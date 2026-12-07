/* Compile against alef/libc (vendored musl) headers — same -I order
 * as libc/Makefile. Hosted glibc/musl are separate modes. */
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* The library under test is PLATFORM=bare, so it deliberately has no exit().
 * This Linux/x86_64 test harness terminates through the host kernel without
 * adding that syscall to libc.a. */
static void
harness_exit(long status)
{
	unsigned long ignored;
	__asm__ __volatile__ ("syscall" : "=a"(ignored) : "a"(60), "D"(status)
		: "rcx", "r11", "memory");
	for (;;)
		;
}

/* Linked against libc/src/{string,stdlib}/*.c compiled as separate,
 * unmodified Obj6 archive members (the table-driven toolchain
 * the implementation). Each check exercises a real code path - non-trivial
 * buffer contents/lengths so a silently wrong implementation doesn't
 * accidentally still produce a "correct-looking" exit. */
int
main(void)
{
#define exit(status) harness_exit(status)
	char buf[32];
	char a[] = "hello world";
	char b[] = "hello worlD";

	if (strlen("static musl") != 11)
		exit(1);

	if (memcmp("abcdef", "abcdef", 6) != 0)
		exit(2);
	if (memcmp("abcdef", "abcXef", 6) == 0)
		exit(3);

	if (strcmp("hello", "hello") != 0)
		exit(4);
	if (strcmp("hello", "hellp") >= 0)
		exit(5);

	if (strncmp(a, b, 10) != 0)
		exit(6);
	if (strncmp(a, b, 11) == 0)
		exit(7);

	memset(buf, 0, sizeof buf);
	memcpy(buf, "0123456789", 10);
	if (memcmp(buf, "0123456789", 10) != 0)
		exit(8);
	if (buf[10] != 0)
		exit(9);

	memset(buf, 'x', 5);
	buf[5] = '\0';
	if (strcmp(buf, "xxxxx") != 0)
		exit(10);

	if (memchr("abcdef", 'd', 6) == 0)
		exit(11);
	if (memchr("abcdef", 'd', 3) != 0)
		exit(12);

	if (strspn("aaab", "a") != 3)
		exit(24);

	if (abs(-7) != 7)
		exit(28);
	if (labs(-1000L) != 1000L)
		exit(29);
	if (llabs(-1LL) != 1LL)
		exit(30);
	if (atoi("  -42") != -42)
		exit(31);
	if (atol("1000") != 1000L)
		exit(32);
	if (atoll("-99") != -99LL)
		exit(33);

	exit(0);
}
