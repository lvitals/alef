/* A global array size expressed as a constant TERNARY expression
 * (`sizeof(long)==8?14:9` - musl's own real <bits/alltypes.h>,
 * `pthread_attr_t`/`pthread_mutex_t`/`mtx_t`, all via this exact
 * idiom, real trigger for <sys/types.h>). `applyarray()`'s own check
 * (type3.c) requires the size expression to already be a literal
 * `OCONST` node, not merely constant-VALUED - `rewrite()` (tree.c)
 * never had a case for `OCOND` (ternary) at all before this, falling
 * to the generic default (recurse into children, return) and never
 * attempting to fold the ternary itself, even when its own condition
 * is a compile-time constant. `case OIF` (statement-level dead-branch
 * elimination) already did the identical fold one level up - this is
 * the same idea at expression level.
 *
 * Expected: 14 - `sizeof(long)==8` is always true on this target
 * (amd64), so the array is really 14 elements; reading past index 8
 * (which the OLD, unfixed size of 9 would have rejected as invalid at
 * the C level, though this port doesn't bounds-check) confirms the
 * REAL folded size took effect, not just that it compiled. */
extern void exit(int);

int arr[1 == 1 ? 14 : 9];

void main(void)
{
	int i;

	for(i = 0; i < 14; i++)
		arr[i] = i;
	exit(arr[13] + 1);
}
