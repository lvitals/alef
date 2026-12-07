/* 6l's OTHER real cross-file job: a real GLOBAL VARIABLE shared across
 * object files - `counter` is DEFINED here, read/written from
 * global_b.l via a bare `extern int counter;` there (native.c's own
 * pre-existing `class == External` Dabs-with-sym path, gen_expr()'s
 * ONAME case - confirmed already correct once 6l could actually
 * resolve it, no native.c change needed for this half).
 *
 * `secret` is the OTHER real bug 6l's own existence exposed and this
 * session fixed: a real C `static` (file-only linkage) global -
 * lex.c's own `static` used to lex as `Tcqual` (an ignored qualifier,
 * same bucket as `const`/`volatile`/`register` - "this port doesn't
 * yet link multiple separately compiled units together, so that
 * distinction is moot", no longer true) instead of Alef's own
 * `Tintern` token - every `static` global from EVERY file came back
 * `global=1` in its own object file regardless, so 6l's own real
 * duplicate-definition check correctly (once `static` meant anything)
 * rejected two UNRELATED files each declaring their own private
 * `static int secret` of the same name - real Lua 5.4's own
 * `lopnames.h`'s `static const char *const opnames[]`, `#include`d
 * verbatim by both lcode.c AND ltests.c, is the real trigger. Both
 * this file and global_b.l declare their OWN `secret`, deliberately
 * with DIFFERENT values - if either accidentally shared the other's
 * storage (the bug this test guards against) or 6l refused to link at
 * all (the collision that bug caused before the `static`->Tintern
 * fix), this test itself wouldn't compile+link+run correctly.
 *
 * Expected (global.exit): (10+5) + 100 + 7 = 122. */
int counter = 10;
static int secret = 100;

int readsecret(void)
{
	return secret;
}
