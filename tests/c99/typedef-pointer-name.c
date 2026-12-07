/* Declarator after `*` whose spelling equals a typedef (grammar accepts
 * indsp Ttypename; no sticky Sym rewrite). */
typedef struct Screen { int n; } SCREEN;

int
main(void)
{
	SCREEN *screen;
	SCREEN other;

	screen = &other;
	screen->n = 3;
	return screen->n == 3 ? 0 : 1;
}
