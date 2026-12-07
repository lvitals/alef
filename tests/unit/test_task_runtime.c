#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#include "alefrt.h"

extern void alef_taskyield(void);

enum { Stressprocs = 100, Localtasks = 200 };

static pthread_key_t donekey;
static pthread_mutex_t donem = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t donecv = PTHREAD_COND_INITIALIZER;
static int doneprocs;
static int localstarted;
static int localfinished;

static void
thread_done(void *unused)
{
	(void)unused;
	pthread_mutex_lock(&donem);
	doneprocs++;
	pthread_cond_signal(&donecv);
	pthread_mutex_unlock(&donem);
}

static void
nested_task(void *unused)
{
	(void)unused;
	alef_taskyield();
}

static void
last_task(void *unused)
{
	(void)unused;
	/* Exercise a task-created task before returning to the root. */
	ALEF_task(nested_task, 0);
	alef_taskyield();
}

static void
root_dies_first(void *unused)
{
	(void)unused;
	pthread_setspecific(donekey, (void*)1);
	ALEF_task(last_task, 0);
	terminate(0);
}

static void
local_task(void *unused)
{
	(void)unused;
	localstarted++;
	alef_taskyield();
	localfinished++;
}

static void overflow(unsigned depth);
static void (*volatile overflow_next)(unsigned) = overflow;

__attribute__((noinline)) static void
overflow(unsigned depth)
{
	volatile unsigned char pad[2048];

	pad[depth & (sizeof pad - 1)] = (unsigned char)depth;
	overflow_next(depth + 1);
	if(pad[0] == 255)
		_exit(99);
}

static void
overflow_task(void *unused)
{
	(void)unused;
	overflow(0);
}

static int
check_guard_page(void)
{
	pid_t pid;
	int status;

	pid = fork();
	if(pid < 0)
		return 0;
	if(pid == 0) {
		ALEFstack = 16*1024;
		ALEF_task(overflow_task, 0);
		_exit(98);
	}
	if(waitpid(pid, &status, 0) != pid)
		return 0;
	return WIFSIGNALED(status) &&
	       (WTERMSIG(status) == SIGSEGV || WTERMSIG(status) == SIGBUS);
}

int
main(void)
{
	int i;

	if(pthread_key_create(&donekey, thread_done) != 0)
		return 1;
	for(i = 0; i < Stressprocs; i++)
		ALEF_proc(root_dies_first, 0);
	pthread_mutex_lock(&donem);
	while(doneprocs != Stressprocs)
		pthread_cond_wait(&donecv, &donem);
	pthread_mutex_unlock(&donem);

	for(i = 0; i < Localtasks; i++)
		ALEF_task(local_task, 0);
	while(localfinished != Localtasks)
		alef_taskyield();
	if(localstarted != Localtasks)
		return 2;
	if(getenv("ALEF_TEST_SKIP_OVERFLOW") == 0 && !check_guard_page())
		return 3;

	printf("task runtime: %d terminating roots, %d local tasks%s\n",
		Stressprocs, Localtasks,
		getenv("ALEF_TEST_SKIP_OVERFLOW") ? "" : ", guard overflow caught");
	return 0;
}
