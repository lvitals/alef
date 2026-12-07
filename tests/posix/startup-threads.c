/* A hosted static program on the Unix platform: crt1.o's _start, __libc_start_main
 * (TLS and thread pointer, stdio, environ), malloc, printf, a system call whose
 * failure sets errno, and pthread_create/join with a per-thread errno. Linked
 * only against libc.a + libposix.a. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <pthread.h>
#include <dlfcn.h>

static void *worker(void *arg)
{
	errno = 7;
	*(int *)arg = errno;
	return arg;
}

int main(int argc, char **argv)
{
	char *m = malloc(100);
	strcpy(m, "heap ok");
	printf("%s argc=%d pid>0:%d\n", m, argc, getpid() > 0);
	errno = 0;
	if (close(-1) != -1 || errno != EBADF) { puts("errno FAIL"); return 1; }
	/* allocator churn across size classes (musl mallocng) */
	{
		char *c[10];
		int i;

		for (i = 0; i < 10; i++) { c[i] = malloc(10 + i * 37); memset(c[i], 1, 10); }
		for (i = 0; i < 10; i++) free(c[i]);
	}
	/* no dynamic loading in a static image: dlopen reports it */
	if (dlopen("libm.so.6", RTLD_NOW) || !dlerror() || dlsym(RTLD_DEFAULT, "printf") || !dlerror()) {
		puts("dl FAIL");
		return 4;
	}
	errno = 3;
	pthread_t t;
	int v = 0;
	if (pthread_create(&t, 0, worker, &v)) { puts("create FAIL"); return 2; }
	void *r;
	pthread_join(t, &r);
	printf("thread errno=%d main errno=%d\n", v, errno);
	return (v == 7 && errno == 3 && r == &v) ? 0 : 3;
}
