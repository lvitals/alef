/* _Thread_local / __thread: every thread gets its own copy of each
 * variable, starting from the initial values (.tdata) or zero (.tbss);
 * block-scope `static __thread`; arrays, structs, addresses taken and
 * passed on. Native backend: local-exec %fs access, PT_TLS from
 * alef-ld. */
#include <pthread.h>
#include <stdio.h>
#include <string.h>

enum { NT = 4 };

struct pt { int x, y; };

_Thread_local int counter = 100;
__thread long zeroed;
static __thread char name[16] = "main";
__thread struct pt pos = { 1, 2 };
static __thread double scale = 1.5;
__thread _Alignas(32) char aligned32[32];

static int
calls(void)
{
	static __thread int n;
	return ++n;
}

static void
bump(int *p, int by)
{
	*p += by;
}

static void *
work(void *arg)
{
	long id = (long)arg;
	int i, ok;
	int *mine = &counter;

	ok = counter == 100 && zeroed == 0 && strcmp(name, "main") == 0 &&
		pos.x == 1 && pos.y == 2 && scale == 1.5 && ((unsigned long)aligned32 & 31) == 0;
	snprintf(name, sizeof name, "t%ld", id);
	for(i = 0; i < 1000 * (id + 1); i++){
		counter++;
		zeroed += 2;
		calls();
	}
	bump(mine, 5);
	pos.x += (int)id;
	scale *= 2;
	ok = ok && counter == 100 + 1000 * (id + 1) + 5 && zeroed == 2000 * (id + 1) &&
		calls() == 1000 * (int)(id + 1) + 1 && pos.x == 1 + id && scale == 3.0 &&
		name[0] == 't' && name[1] == '0' + id;
	return (void*)(long)ok;
}

int
main(void)
{
	pthread_t t[NT];
	void *r;
	long i;
	int ok = 1;

	counter = 7;
	for(i = 0; i < NT; i++)
		pthread_create(&t[i], 0, work, (void*)i);
	for(i = 0; i < NT; i++){
		pthread_join(t[i], &r);
		ok = ok && r != 0;
	}
	/* the main thread's copies are untouched by the workers */
	ok = ok && counter == 7 && zeroed == 0 && strcmp(name, "main") == 0 &&
		pos.x == 1 && calls() == 1;
	printf("%s\n", ok ? "ok" : "FAIL");
	return !ok;
}
