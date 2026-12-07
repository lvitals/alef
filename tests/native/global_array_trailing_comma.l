/* A trailing comma in a global array initializer list (real, standard
 * C99 - `int tab[4] = {1, 2, 3, 4,};`) - self-hosting this project's
 * own compiler through itself (Makefile.alef) found this crashing the
 * native backend outright.
 *
 * `zelist`'s own grammar (parl.y) already accepts a trailing comma for
 * free: `zelist: zexpr | ...`, and `zexpr` itself has always had a
 * leading empty alternative (`$$ = nil;`, originally only for a
 * `for(;;)` clause's optional pieces) - so `zelist ',' zelist`'s
 * SECOND operand, for the nothing left after a trailing comma, simply
 * reduces to nil, the same way `setlist`'s own `sname` already does
 * for a trailing comma in an enum body. `writeinitlist()` (native.c)
 * recursed into that nil node unconditionally, with no guard - unlike
 * every other OLIST-walking function in that same file.
 *
 * Expected: exit(3) (tab[2]). */
extern void exit(int);

int tab[4] = {
	1,
	2,
	3,
	4,
};

void main(void)
{
	exit(tab[2]);
}
