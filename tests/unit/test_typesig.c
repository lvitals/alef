#define _POSIX_C_SOURCE 200809L
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../include/compat/alefrt.h"

int
main(void)
{
	AlefChan *c;
	pid_t pid;
	int status, value;

	c = ALEF_chana(1, (int)sizeof(int));
	ALEF_sndint(c, 42, 0x12345678);
	pid = fork();
	if(pid == 0) {
		int fd = open("/dev/null", O_WRONLY);
		if(fd >= 0) {
			dup2(fd, 2);
			close(fd);
		}
		(void)ALEF_rcvint(c, 0x76543210);
		_exit(0);
	}
	if(pid < 0 || waitpid(pid, &status, 0) != pid ||
	   !WIFSIGNALED(status) || WTERMSIG(status) != SIGABRT) {
		fprintf(stderr, "typesig mismatch was not rejected\n");
		return 1;
	}
	value = ALEF_rcvint(c, 0x12345678);
	ALEF_chanu(c);
	if(value != 42) {
		fprintf(stderr, "matching typesig damaged channel value\n");
		return 1;
	}
	printf("typesig mismatch rejected; matching signature passed\n");
	return 0;
}
