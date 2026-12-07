/* A struct/union's own TRAILING size padding - type3.c's unshape()/
 * main aggregate builder/tupleof() all compute a fresh aggregate's own
 * final size as `t->size = alignsize(offset, t->align)` (this
 * session's own fix, right after maxalign() computes the real
 * ->align from the aggregate's own members). An EARLIER version of
 * that same fix called decl.c's own shared align() function instead
 * (`t->size = align(offset, t)`) - looking correct (align() rounds a
 * value up to a Type's own ->align, exactly what's needed here), but
 * align()'s own `if(p==0 || t->size==0) return val;` guard (meant to
 * skip aligning against a member of a genuinely zero-size/incomplete
 * type) ALWAYS saw t->size==0 at this exact call site, since t->size
 * itself hasn't been assigned yet - computing it is the whole point
 * of the call - silently skipping the rounding every single time.
 *
 * A plain STRUCT (not a union) whose last member leaves the running
 * offset short of the struct's own real alignment is the cleanest
 * isolated repro: `{ long i; char c; }`, an 8-byte-aligned 8+1=9
 * logical bytes, needs rounding up to 16 - real, unmodified Lua 5.4's
 * own real trigger was lobject.h's TValue (`Value value_; lu_byte
 * tt_;`), this exact shape.
 *
 * Expected: exit(16). */
extern void exit(int);

typedef struct U {
	long i;
	char c;
} U;

void main(void)
{
	exit((int)sizeof(U));
}
