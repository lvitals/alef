/* See global_a.l - reads/writes its real, shared `counter`, and
 * declares its OWN, unrelated, same-named `static int secret` (real
 * file-only linkage - must NOT collide with global_a.l's own `secret`,
 * a completely different variable that merely happens to share a
 * spelling, exactly like two separate real C translation units'
 * private statics never do - 6l must link this without a "defined more
 * than once" error) - AND reads it back, from THIS file, the second
 * one 6l links (global_a.l, with its own real data, comes first) -
 * this used to read back the WRONG value (silently - no link error at
 * all): `globaladdr()` baked `Elf64DataBase + <this file's own LOCAL
 * offset>` as an immediate, correct only when this file's own data
 * segment lands at 6l's merged offset 0 (true for the FIRST file
 * linked, global_a.l, but NOT for this one, whose real data segment
 * starts wherever global_a.l's own ends) - found and fixed
 * (native.c's new dataref()/nativeobjmode) building this very test.
 */
extern int counter;
extern int readsecret(void);
extern void _exit(int);	/* no libc here: alef-cc lowers _exit to exit_group(2) */

static int secret = 7;

int readmysecret(void)
{
	return secret;
}

void main(void)
{
	counter = counter + 5;
	_exit(counter + readsecret() + readmysecret());
}
