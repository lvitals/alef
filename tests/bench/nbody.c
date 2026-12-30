/* Doubles: loads, stores and arithmetic on arrays of coordinates. */
#include <stdio.h>

enum { N = 64 };

static double px[N], py[N], vx[N], vy[N], m[N];

int
main(void)
{
	double dx, dy, d, e;
	int i, j, step;

	for(i = 0; i < N; i++) {
		px[i] = i * 3 % 17;
		py[i] = i * 5 % 23;
		m[i] = 1 + i % 4;
	}
	for(step = 0; step < 1200; step++) {
		for(i = 0; i < N; i++)
			for(j = 0; j < N; j++) {
				dx = px[j] - px[i];
				dy = py[j] - py[i];
				d = m[j] / (dx * dx + dy * dy + 1.0);
				vx[i] += dx * d * 0.001;
				vy[i] += dy * d * 0.001;
			}
		for(i = 0; i < N; i++) {
			px[i] += vx[i] * 0.001;
			py[i] += vy[i] * 0.001;
		}
	}
	e = 0;
	for(i = 0; i < N; i++)
		e += m[i] * (vx[i] * vx[i] + vy[i] * vy[i]);
	printf("%.6f\n", e);
	return 0;
}
