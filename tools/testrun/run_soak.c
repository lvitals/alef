/* Soak run: start every given program at once with `-t SECONDS`, wait
 * for all of them (killing any that outlives SECONDS by more than a
 * grace period), and require each to exit 0. A program's output goes
 * to <logdir>/<name>.log; its last lines are shown. tests/stress/
 * kvserver.l is the program this is for: in -t mode it checks every
 * reply and fails if its memory keeps growing.
 *
 * Usage: run_soak <seconds> <logdir> <program>...
 */
#include "util.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { Maxprog = 8, Grace = 300, Tail = 6 };

static void
showtail(const char *path)
{
	FILE *f;
	char lines[Tail][512];
	int n, i;

	f = fopen(path, "r");
	if(f == NULL)
		return;
	n = 0;
	while(fgets(lines[n % Tail], sizeof lines[0], f) != NULL)
		n++;
	fclose(f);
	for(i = n > Tail ? n - Tail : 0; i < n; i++)
		printf("    | %s", lines[i % Tail]);
}

int
main(int argc, char **argv)
{
	pid_t pid[Maxprog];
	char log[Maxprog][TR_MaxPath], secs[32];
	const char *base;
	int n, i, st, status, left, fd;
	time_t end;

	if(argc < 4) {
		fprintf(stderr, "usage: %s <seconds> <logdir> <program>...\n", argv[0]);
		return 2;
	}
	snprintf(secs, sizeof secs, "%d", atoi(argv[1]));
	n = argc - 3;
	if(n > Maxprog)
		n = Maxprog;
	for(i = 0; i < n; i++) {
		base = strrchr(argv[3+i], '/');
		base = base ? base + 1 : argv[3+i];
		snprintf(log[i], sizeof log[i], "%s/%s.log", argv[2], base);
		pid[i] = fork();
		if(pid[i] < 0) {
			perror("fork");
			return 2;
		}
		if(pid[i] == 0) {
			fd = open(log[i], O_WRONLY|O_CREAT|O_TRUNC, 0644);
			if(fd >= 0) {
				dup2(fd, 1);
				dup2(fd, 2);
				close(fd);
			}
			execl(argv[3+i], argv[3+i], "-t", secs, (char*)0);
			_exit(127);
		}
		printf("started %s (pid %d), log %s\n", argv[3+i], (int)pid[i], log[i]);
	}
	fflush(stdout);
	end = time(NULL) + atoi(argv[1]) + Grace;
	status = 0;
	left = n;
	while(left > 0) {
		pid_t w;

		w = waitpid(-1, &st, WNOHANG);
		if(w == 0) {
			if(time(NULL) > end) {
				for(i = 0; i < n; i++)
					if(pid[i] > 0)
						kill(pid[i], SIGKILL);
			}
			sleep(1);
			continue;
		}
		if(w < 0) {
			if(errno == EINTR)
				continue;
			break;
		}
		for(i = 0; i < n; i++)
			if(pid[i] == w)
				break;
		if(i == n)
			continue;
		pid[i] = 0;
		left--;
		if(WIFEXITED(st) && WEXITSTATUS(st) == 0)
			printf("ok: %s\n", argv[3+i]);
		else {
			printf("FAIL: %s (%s %d)\n", argv[3+i],
				WIFEXITED(st) ? "exit" : "signal",
				WIFEXITED(st) ? WEXITSTATUS(st) : WTERMSIG(st));
			status = 1;
		}
		showtail(log[i]);
		fflush(stdout);
	}
	return status;
}
