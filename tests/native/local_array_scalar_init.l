/* A `{...}`-list LOCAL (automatic) initializer for an array of SCALARS
 * (`int arr[3] = {1, 2, 3};`) - the current implementation's own "Falta fazer" #1 once
 * tracked this as an open, unreproduced bug ("só arr[0]==1 bate,
 * arr[1]/arr[2] ficam com outro valor"), found while testing the fix
 * for scalar_comma_init.l's own OILIST/detuple() work.
 *
 * Re-tested directly against the native backend (`alefc -6`) with no
 * further change needed: expandinit()'s own TARRAY branch (decl.c)
 * already produces one real per-element assignment, and all three
 * elements land correctly - the bug does not reproduce today. This
 * file is the permanent regression test that was missing (only the
 * TADT/struct case, local_aggr_init.l, had one before).
 *
 * Expected: 1+2+4 = 7, all three elements correctly assigned. */
extern void exit(int);

void main(void)
{
	int arr[3] = {1, 2, 3};
	int r;

	r = 0;
	if(arr[0] == 1)
		r = r + 1;
	if(arr[1] == 2)
		r = r + 2;
	if(arr[2] == 3)
		r = r + 4;
	exit(r);
}
