/* Shared helpers for host test runners. System cc only. */
#include "util.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <dirent.h>

int
tr_copy(char *out, size_t cap, const char *a)
{
	size_t n;

	n = strlen(a);
	if(n + 1 > cap)
		return 0;
	memcpy(out, a, n + 1);
	return 1;
}

int
tr_join(char *out, size_t cap, const char *a, const char *b)
{
	size_t na, nb;

	na = strlen(a);
	nb = strlen(b);
	if(na + nb + 1 > cap)
		return 0;
	memcpy(out, a, na);
	memcpy(out + na, b, nb + 1);
	return 1;
}

int
tr_join3(char *out, size_t cap, const char *a, const char *b, const char *c)
{
	size_t na, nb, nc;

	na = strlen(a);
	nb = strlen(b);
	nc = strlen(c);
	if(na + nb + nc + 1 > cap)
		return 0;
	memcpy(out, a, na);
	memcpy(out + na, b, nb);
	memcpy(out + na + nb, c, nc + 1);
	return 1;
}

int
tr_readfile(const char *path, char *buf, size_t cap)
{
	FILE *f;
	size_t n;

	f = fopen(path, "rb");
	if(!f)
		return -1;
	n = fread(buf, 1, cap - 1, f);
	fclose(f);
	buf[n] = 0;
	return (int)n;
}

int
tr_read_exit(const char *path, int *out)
{
	char buf[64];
	char *end;
	long v;

	if(tr_readfile(path, buf, sizeof buf) < 0)
		return 0;
	v = strtol(buf, &end, 10);
	if(end == buf)
		return 0;
	*out = (int)v;
	return 1;
}

int
tr_mkdtemp(char *out, size_t cap, const char *prefix)
{
	char tmpl[TR_MaxPath];

	if(!tr_join(tmpl, sizeof tmpl, prefix, ".XXXXXX"))
		return -1;
	if(!mkdtemp(tmpl))
		return -1;
	if(!tr_copy(out, cap, tmpl)){
		rmdir(tmpl);
		return -1;
	}
	return 0;
}

static void
rmtree_rec(const char *path)
{
	DIR *d;
	struct dirent *e;
	char child[TR_MaxPath];
	struct stat st;

	d = opendir(path);
	if(!d){
		unlink(path);
		return;
	}
	while((e = readdir(d)) != NULL){
		if(!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
			continue;
		if(!tr_join3(child, sizeof child, path, "/", e->d_name))
			continue;
		if(lstat(child, &st) != 0)
			continue;
		if(S_ISDIR(st.st_mode))
			rmtree_rec(child);
		else
			unlink(child);
	}
	closedir(d);
	rmdir(path);
}

void
tr_rmtree(const char *path)
{
	if(path && path[0])
		rmtree_rec(path);
}

static volatile sig_atomic_t tr_timed_out;

static void
tr_alarm_handler(int sig)
{
	(void)sig;
	tr_timed_out = 1;
}

int
tr_run(char *const argv[], int *status, const char *outpath)
{
	pid_t pid;
	int st, fd;

	pid = fork();
	if(pid < 0)
		return -1;
	if(pid == 0){
		if(outpath){
			fd = open(outpath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
			if(fd >= 0){
				dup2(fd, 1);
				dup2(fd, 2);
				close(fd);
			}
		}
		execvp(argv[0], argv);
		_exit(127);
	}
	if(waitpid(pid, &st, 0) < 0)
		return -1;
	if(WIFEXITED(st))
		*status = WEXITSTATUS(st);
	else if(WIFSIGNALED(st))
		*status = 128 + WTERMSIG(st);
	else
		*status = 1;
	return 0;
}

int
tr_run_timeout(char *const argv[], int *status, const char *outpath, unsigned timeout_sec)
{
	pid_t pid;
	int st, fd;
	struct sigaction sa, old;

	tr_timed_out = 0;
	memset(&sa, 0, sizeof sa);
	sa.sa_handler = tr_alarm_handler;
	sigaction(SIGALRM, &sa, &old);

	pid = fork();
	if(pid < 0){
		sigaction(SIGALRM, &old, NULL);
		return -1;
	}
	if(pid == 0){
		if(outpath){
			fd = open(outpath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
			if(fd >= 0){
				dup2(fd, 1);
				dup2(fd, 2);
				close(fd);
			}
		}
		execvp(argv[0], argv);
		_exit(127);
	}
	alarm(timeout_sec);
	if(waitpid(pid, &st, 0) < 0){
		if(errno == EINTR && tr_timed_out){
			kill(pid, SIGKILL);
			waitpid(pid, &st, 0);
			*status = 124;
			alarm(0);
			sigaction(SIGALRM, &old, NULL);
			return 0;
		}
		alarm(0);
		sigaction(SIGALRM, &old, NULL);
		return -1;
	}
	alarm(0);
	sigaction(SIGALRM, &old, NULL);
	if(WIFEXITED(st))
		*status = WEXITSTATUS(st);
	else if(WIFSIGNALED(st))
		*status = 128 + WTERMSIG(st);
	else
		*status = 1;
	return 0;
}

int
tr_setenv(const char *k, const char *v)
{
	return setenv(k, v, 1);
}

int
tr_isfile(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

int
tr_isexec(const char *path)
{
	return access(path, X_OK) == 0;
}

int
tr_contains(const char *hay, const char *needle)
{
	return hay && needle && strstr(hay, needle) != NULL;
}
