/* A local (automatic) array `{...}` initializer with an element size
 * greater than 1 byte - decl.c's own expandinit() used to compute
 * each element's own store address as `field + i*t->next->size`
 * (`t->next->size` the element's own real byte size, meant as a
 * plain byte offset) - but `field` decays to a real, typed pointer
 * there (real C's array-to-pointer decay), so type.c's own tmathop()
 * ALREADY scales that `OADD`'s integer operand by the SAME pointee
 * size - double-scaling every element but the first (`i==0`, where
 * doubling zero is still zero)
 * to 8x too far an offset, corrupting adjacent stack memory instead
 * of writing the real slot. Confirmed for real: ltm.c's own local
 * `static const char *const luaT_eventname[]` array (unmodified Lua
 * 5.4) - `luaT_eventname[1]` ("__newindex") read back as a wild,
 * bogus pointer instead.
 *
 * Expected: 10+20+30 = 60, each element landing at its own real
 * (unscaled-again) slot. */
extern void exit(int);

void main(void)
{
	int arr[3] = {10, 20, 30};

	exit(arr[0] + arr[1] + arr[2]);
}
