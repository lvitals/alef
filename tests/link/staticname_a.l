/* Real trigger: lua/liolib.c's own f_seek()/f_setvbuf(), unmodified
 * Lua 5.4/5.5 - each declares its OWN `static const int mode[]` AND
 * `static const char *const modenames[]`, same two bare names, in TWO
 * DIFFERENT functions, each with genuinely different content. Real C:
 * two separate storage locations. This compiler's own symbol table
 * has exactly one canonical Sym* per spelling file-wide (decl.c) -
 * disambiguating same-named local statics needs BOTH Sym* and the
 * per-declaration Tinfo* (native.c's globals[] dedup key), and - the
 * bug THIS test is really for - the object-file symbol/relocation
 * NAME each one gets exported under also has to stay unique, or 6l's
 * own by-name symbol resolution (link.c's findglobalsym()) can't
 * tell two same-named object-file symbols apart and silently
 * resolves a reference meant for one against the other instead.
 *
 * staticname_b.l has both colliding functions (same globals[] - one
 * per compiled FILE, so the collision only happens within one .o,
 * exactly like liolib.c's own two functions do); this file just calls
 * both and combines their results, same shape as every other
 * tests/link/*_a.l file.
 *
 * Expected: f_seek("cur") finds "cur" at index 1 of its OWN list
 * ({"set","cur","end"}), maps through its OWN mode[] to 2 (mode[1]);
 * f_setvbuf("full") finds "full" at index 1 of ITS OWN, genuinely
 * different list ({"no","full","line"}), maps through ITS OWN mode[]
 * to 50 (mode[1]) - 2 + 50 = 52. Before the object-file symbol-naming
 * fix, f_setvbuf's own modenames/mode silently aliased f_seek's, so
 * f_setvbuf("full") either failed the lookup entirely or returned the
 * wrong function's own value. */
extern int f_seek(char *whence);
extern int f_setvbuf(char *mode);
extern void _exit(int);	/* no libc here: alef-cc lowers _exit to exit_group(2) */

void main(void)
{
	_exit(f_seek("cur") + f_setvbuf("full"));
}
