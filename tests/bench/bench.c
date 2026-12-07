/*
 * CPU benchmark (make measure-speed):
 * integer loops over locals, array indexing, calls and string hashing -
 * the shapes the IR selector's register use affects.  The checksum keeps
 * every result live and checks the code is still right.
 */
#include <stdio.h>
#include <string.h>

enum { N = 5000000, M = 220 };

static char sieve[N];
static int ma[M][M], mb[M][M], mc[M][M];

static int
primes(void)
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
	return n;
}

static long
matmul(void)
{
	int i, j, k;
	long s;

	for(i = 0; i < M; i++)
		for(j = 0; j < M; j++) {
			ma[i][j] = i + j;
			mb[i][j] = i - j;
		}
	for(i = 0; i < M; i++)
		for(j = 0; j < M; j++) {
			s = 0;
			for(k = 0; k < M; k++)
				s += ma[i][k] * mb[k][j];
			mc[i][j] = (int)s;
		}
	s = 0;
	for(i = 0; i < M; i++)
		s += mc[i][i];
	return s;
}

static unsigned
hash(const char *p)
{
	unsigned h;

	h = 5381;
	while(*p)
		h = h * 33 + (unsigned char)*p++;
	return h;
}

static unsigned
strings(void)
{
	char buf[64];
	unsigned h;
	int i;

	h = 0;
	for(i = 0; i < 1000000; i++) {
		snprintf(buf, sizeof buf, "key-%d-%d", i, i * 7);
		h ^= hash(buf) + (unsigned)i;
	}
	return h;
}

static int
fib(int n)
{
	return n < 2 ? n : fib(n - 1) + fib(n - 2);
}

int
main(void)
{
	long sum;

	sum = primes();
	sum += matmul();
	sum += strings();
	sum += fib(33);
	printf("%ld\n", sum);
	return 0;
}
