/*
 * The iterator operator `lo::hi` makes the *whole statement* that
 * contains it run once per counter value lo, lo+1, ..., hi-1 (not at
 * all if hi <= lo); each time, the `::` expression yields the counter.
 * Both bounds are evaluated once, before the first iteration.
 * Assigning the iterator to a variable (`i=0::n`) names the counter,
 * and that assignment happens before the rest of the statement is
 * evaluated, so `i` can be used anywhere in it. An iterator is legal
 * wherever an expression is - including a function argument.
 *
 * With several iterators in one statement the loops nest, in an
 * undefined order - see mul() for a matrix product in two statements.
 */
#include <alef.h>

typedef int Matrix[3][3];

void
mul(Matrix r, Matrix a, Matrix b)
{
	int i, j, k;

	r[0::3][0::3] = 0;
	r[i=0::3][j=0::3] += a[i][k=0::3]*b[k][j];
}

int
slen(byte *s)
{
	int n;

	n = 0;
	while(s[n])
		n++;
	return n;
}

void
copy(byte *to, byte *from)
{
	int i;

	to[i] = from[i=0::slen(from)+1];	/* includes the NUL */
}

void
main(void)
{
	int i, a[10], sum;
	byte buf[32];
	Matrix m, id, r;

	a[i=0::10] = i*i;
	print("%d ", a[0::10]);		/* an iterator as an argument */
	print("\n");

	sum = 0;
	sum += a[0::10];
	print("sum = %d\n", sum);

	print("empty range: ");
	print("%d ", 5::5);		/* hi <= lo: never runs */
	print("\n");

	copy(buf, "iterators");
	print("copy: %s\n", buf);

	m[i=0::3][0::3] = i+1;
	id[0::3][0::3] = 0;
	id[i=0::3][i] = 2;
	mul(r, m, id);
	for(i = 0; i < 3; i++)
		print("%d %d %d\n", r[i][0], r[i][1], r[i][2]);
}
