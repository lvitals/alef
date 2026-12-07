/* real C's `typedef struct S S; struct S {...};` forward-then-complete
 * idiom (lauxlib.h's own `luaL_Buffer`, whose trailing member is a
 * >1KB buffer): every USE of the typedef name gets its own fresh TXXX
 * copy (rawlex()'s own Ttypename case), tagged back to the tag Sym for
 * later resolution. A member access lazily resolves that shell through
 * typechk()'s own generic "if TXXX, typesut()" epilogue - but a LOCAL
 * VARIABLE's declared type never passes through typechk() at all, so
 * scopeis() (decl.c) used to read a still-stale, zero-sized shell's
 * ->size when carving out this local's own stack slot, even though
 * the struct itself was ALREADY fully completed by the time this
 * function was parsed. Confirmed catastrophic, not just wrong: the
 * phantom zero-byte slot let a SECOND local alias the exact same
 * offset, and writing through the real (>1KB) struct corrupted
 * whatever sat next on the frame. Fixed by resolving a still-TXXX
 * declared type (typesut()) before trusting its ->size, in scopeis()
 * itself - the same defence every other TXXX-tolerant call site in
 * this codebase already applies. */
typedef struct Buf Buf;

struct Buf {
	char *p;
	unsigned long n;
	char data[1024];
};

static int check(void)
{
	int i;
	Buf b;

	i = 42;
	b.n = 7;
	b.data[0] = 'A';
	b.data[1000] = 'Z';

	/* If `b` aliased `i`'s own 4-byte slot (the bug), writing through
	 * `b` would have clobbered `i` well before this point. */
	if(i != 42)
		return 1;
	if(b.n != 7)
		return 2;
	if(b.data[0] != 'A' || b.data[1000] != 'Z')
		return 3;
	return 0;
}

int main(void)
{
	return check();
}
