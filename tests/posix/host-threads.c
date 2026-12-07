/* Host-TCB mode: a dynamic executable that also loads the host libc
 * (glibc, via a DT_NEEDED .so), so ld.so owns %fs before Alef's crt1
 * runs. pthread_create must still work (delegated to the host's, see
 * libc/src/thread/alef_host_thread.c) with a per-thread errno,
 * concurrent malloc, join results and detached threads. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>

extern const char *gnu_get_libc_version(void);	/* host libc only */

static void *worker(void *arg)
{
	long id = (long)arg, i;

	for (i = 0; i < 5000; i++) {
		char *p = malloc(16 + i % 100);

		errno = (int)id;
		memset(p, (int)id, 16);
		if (errno != id) return 0;
		free(p);
	}
	return (void *)(id * 10);
}

int main(void)
{
	pthread_t t[6];
	void *r;
	long i;
	int bad = 0;

	if (!gnu_get_libc_version()) return 5;
	errno = 3;
	for (i = 0; i < 6; i++)
		if (pthread_create(&t[i], 0, worker, (void *)(i + 1))) {
			puts("create FAIL");
			return 2;
		}
	for (i = 0; i < 6; i++) {
		pthread_join(t[i], &r);
		if ((long)r != (i + 1) * 10) bad++;
	}
	if (pthread_create(&t[0], 0, worker, (void *)9) || pthread_detach(t[0]))
		bad++;
	printf("host threads bad=%d main errno=%d\n", bad, errno);
	return bad || errno != 3;
}
