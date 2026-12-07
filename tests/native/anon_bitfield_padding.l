/* An anonymous bitfield (no declarator name, just a width) used as
 * pure struct padding - musl's own real <bits/alltypes.h>, `struct
 * timespec`'s own `int :8*(sizeof(time_t)-sizeof(long))*(__BYTE_ORDER
 * ==4321);` (real trigger for <sys/types.h>/<sys/stat.h>/<poll.h>/
 * <signal.h>/<time.h>, all pulling this same header in). "Bitfields"
 * was already catalogued as a missing feature - this covers only the
 * ANONYMOUS slice (nothing can ever read one by name, so only the
 * padding BYTE COUNT it contributes to the struct's own layout
 * matters); a NAMED bitfield still isn't supported (real per-bit
 * storage, a separate, bigger feature with no real trigger yet).
 *
 * A zero-width anonymous bitfield contributes NOTHING (the real
 * `struct timespec` case on this LP64 target: `sizeof(time_t)==
 * sizeof(long)==8`, so the width expression is genuinely 0) - a
 * nonzero one contributes `ceil(width/8)` bytes of real padding.
 * Both shapes tested here via the size of the surrounding struct.
 *
 * Expected: 1 (zero-width contributes nothing) + 2 (nonzero-width
 * contributes exactly ceil(20/8)=3 bytes: 1+3+1=5) = 3. */
struct zerowidth {
	int a;
	int :0;
	int b;
};

struct withpad {
	char a;
	long :20;	/* long: an int :20 is invalid where int is 16 bits (Z80) */
	char b;
};

extern void exit(int);

void main(void)
{
	int r;

	r = 0;
	if(sizeof(struct zerowidth) == 8)
		r = r + 1;
	if(sizeof(struct withpad) == 5)
		r = r + 2;
	exit(r);
}
