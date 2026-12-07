#include <pthread.h>

extern __thread int shared;
static __thread int priv = 10;
int getpriv(void);

static void *
other(void *arg)
{
	(void)arg;
	shared += 100;
	return (void*)(long)(shared == 141 && priv == 10 && getpriv() == 3);
}

int
main(void)
{
	pthread_t t;
	void *r;

	shared++;
	priv++;
	pthread_create(&t, 0, other, 0);
	pthread_join(t, &r);
	return !(r != 0 && shared == 42 && priv == 11 && getpriv() == 3);
}
