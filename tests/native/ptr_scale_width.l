/* Pointer arithmetic (`ptr + i`) scales `i` by `sizeof(*ptr)` - real C
 * semantics require this scaling to happen at POINTER WIDTH (8 bytes
 * on amd64), never at the index expression's own original type's
 * width, however narrow that happens to be. type.c's own tmathop()
 * used to synthesize the scale multiplication (`i * sizeof(*ptr)`)
 * typed as a plain 32-bit `int` regardless - correct only as long as
 * the SCALED product never exceeds 32 bits, but silently wrong once
 * it does: native.c emitted a real 32-bit `shl`/`imul` to compute the
 * byte offset, losing the overflow bit before it ever reached the
 * pointer addition - lstring.c's own real trigger, unmodified Lua
 * 5.4 (`tb->hash[lmod(h, tb->size)]`, `h` a full, unmasked 32-bit
 * hash value once `tb->size` was 0) crashed on exactly this shape,
 * confirmed via gdb against a real running process before this fix.
 *
 * `h & mask` here (mask = all-ones) deliberately keeps `h` fully
 * unmasked - the same "large, no small-range guarantee" index shape
 * that exposed the bug - `sizeof(long)` (8) as the scale factor, so
 * the correct product overflows 32 bits (h is close to UINT_MAX) by
 * a wide, unambiguous margin.
 *
 * Expected: exit(7) - the correctly-scaled address lands far past a
 * 4GB-out threshold from base; the OLD, truncated-to-32-bits address
 * would have stayed well under it (bit-for-bit reproduced by hand in
 * this same test's own commit message/implementation entry). */
extern void exit(int);

void main(void)
{
	long *base;
	unsigned int h, mask;
	long *p;

	base = (long*)0x600000;
	h = 0x4e4ec2b4;
	mask = 0xffffffff;
	p = base + (h & mask);
	if((unsigned long)p > 0x600000 + 0x100000000)
		exit(7);
	exit(2);
}
