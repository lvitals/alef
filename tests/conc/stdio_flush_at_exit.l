/*
 * libc stdio from Alef: falling off the end of main must flush it
 * (terminate() -> exits() -> exit()), and must still let a live proc
 * finish first. The end of main used to be a raw SYS_exit: nothing
 * below was ever printed when stdout is a pipe.
 */
#include <stdio.h>
#include <unistd.h>

void
late(void)
{
	usleep(100000);
	printf("proc after main\n");
}

void
main(void)
{
	proc late();
	printf("main ends\n");
}
