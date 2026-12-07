/* Companion to tests/c99/for-loop-decl-qualifier.c: a for-loop-scoped
 * `const` declarator (parl.y's `Tfor '(' sclass xtname vardecllist
 * ...` alternative) must reject a write through it, the same as any
 * other `const` pointer - proves the qualifier fix actually reaches
 * the declared type, not just that qualifier-preserving reads still
 * compile. */
struct S { int x; };

int main(void)
{
	struct S s = { 0 };

	for(const struct S *p = &s; p; p = 0) {
		p->x = 1;
	}
	return 0;
}
