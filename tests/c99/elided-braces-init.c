/* C99 6.7.9/9,13: the braces around a subaggregate may be elided, so a
 * flat initializer list fills the innermost slots in declaration order.
 * Both directions used to be wrong in a global initializer: a flat list
 * against T[N][M] gave each element to a whole ROW (writing a row's
 * worth of bytes out of a single scalar), and a single scalar against an
 * aggregate did the same one level up. Every table in libc/src/locale
 * (jis0208[84][94], gb18030[126][190], ...) is written the first way;
 * musl's own c_locale.c is written the second. */
#include <string.h>

static const unsigned short tab[3][4] = {
	1,2,3,4,
	5,6,7,8,
	9,10,11,12,
};

/* Deeper nesting, and fewer elements than slots: the rest stays zero. */
static const int deep[2][2][2] = { 1,2,3,4,5 };

/* Still correct when the braces ARE written out. */
static const unsigned short braced[3][2] = { {1,2}, {3,4}, {5,6} };

struct outer {
	const void *cat[6];
	int tail;
};

static const struct outer zeroed = { 0 };

struct first {
	int row[3];
	int tail;
};

static const struct first one = { 7 };

int
main(void)
{
	int i, j, k;
	unsigned short want;
	static const int wantdeep[8] = { 1,2,3,4,5,0,0,0 };

	want = 1;
	for(i = 0; i < 3; i++)
		for(j = 0; j < 4; j++, want++)
			if(tab[i][j] != want)
				return 1;

	for(i = 0, k = 0; i < 2; i++)
		for(j = 0; j < 2; j++)
			for(want = 0; want < 2; want++, k++)
				if(deep[i][j][want] != wantdeep[k])
					return 2;

	want = 1;
	for(i = 0; i < 3; i++)
		for(j = 0; j < 2; j++, want++)
			if(braced[i][j] != want)
				return 3;

	for(i = 0; i < 6; i++)
		if(zeroed.cat[i] != NULL)
			return 4;
	if(zeroed.tail != 0)
		return 5;

	if(one.row[0] != 7 || one.row[1] != 0 || one.row[2] != 0 || one.tail != 0)
		return 6;

	return 0;
}
