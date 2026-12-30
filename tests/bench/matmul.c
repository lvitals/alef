/* Two-dimensional int arrays: scaled indexes, multiply and add. */
#include <stdio.h>

enum { M = 260 };

static int ma[M][M], mb[M][M], mc[M][M];

int
main(void)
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
		s += mc[i][i / 2] * (i + 1L);
	printf("%ld\n", s);
	return 0;
}
