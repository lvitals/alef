/* C99 designated array initializers (real, standard C99 - `[N] =
 * value`) - self-hosting this project's own compiler through itself
 * (Makefile.alef) found this unsupported outright: misc.c's own
 * `char not[Nrops] = { [OEQ] = ONEQ, ... };`/type2.c's own
 * `char *tname[] = { [TXXX] = "UNRESOLVED", ... };`.
 *
 * `zelist`'s own `'[' expr ']' expr` alternative (parl.y) is this
 * project's own native Alef spelling of the identical idea (no `=`) -
 * a new `'[' expr ']' '=' expr` alternative accepts real C99's own
 * spelling too, both producing the same `OINDEX(index, value)` node
 * shape. native.c's own writeinit()/writeinitlist() (the native
 * backend's global-initializer writers) needed a matching
 * designatedidx() to recognize an OINDEX element and write it at its
 * own explicit position instead of the running sequential cursor,
 * exactly like real C99's own semantics (an explicit index resets the
 * cursor; later plain elements continue on from there).
 *
 * Expected: exit(30) (tab[2], out of order in source). */
extern void exit(int);

int tab[4] = {
	[3] = 40,
	[0] = 10,
	[2] = 30,
	[1] = 20,
};

void main(void)
{
	exit(tab[2]);
}
