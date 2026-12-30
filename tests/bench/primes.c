/* A byte array indexed by a variable, stored in a tight loop. */
#include <stdio.h>
#include <string.h>

enum { N = 5000000 };

static char sieve[N];

int
main(void)
{
	int i, j, n;

	memset(sieve, 1, sizeof sieve);
	n = 0;
	for(i = 2; i < N; i++) {
		if(!sieve[i])
			continue;
		n++;
		for(j = i + i; j < N; j += i)
			sieve[j] = 0;
	}
	printf("%d\n", n);
	return 0;
}
