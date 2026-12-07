/* `++x`/`--x`, the PREFIX forms (OEINC/OEDEC - parl.y's own `Tinc
 * castexpr`/`Tdec castexpr`) - ldebug.c's own real trigger (unmodified
 * Lua 5.4), `++p`/`--p` read immediately as a value, not just used as
 * a bare statement. A real, separate node from OPINC/OPDEC's postfix
 * `x++`/`x--` - an earlier note in native.c calling the prefix form
 * nonexistent in this grammar was simply wrong.
 *
 * Covers: a bare statement (`++a;`, old-vs-new moot - shares
 * gen_stmt()'s existing OPINC/OPDEC case), a plain local read as a
 * value (`r = ++a;` - the NEW value, unlike postfix), and prefix
 * through a pointer dereference as a value (`++(*p)`/`--(*p)`,
 * exercising the OIND branch of gen_expr()'s own OEINC/OEDEC case).
 *
 * Expected (by hand, then mod 256 the same way exit() always
 * truncates): a=5,++a->6(stmt); r=++a->a=7,r=7; r=r*100+--b(b:10->9)
 * =709; p=&arr[1](200); r=r*10+ ++(*p)(*p:200->201)=7291;
 * r=r*10+ --(*p)(*p:201->200)=73110; 73110 mod 256 = 150. */
extern void exit(int);

void main(void)
{
	int a, b, r;
	int arr[3];
	int *p;

	a = 5;
	++a;
	r = ++a;

	b = 10;
	r = r*100 + --b;

	arr[0] = 100; arr[1] = 200; arr[2] = 300;
	p = &arr[1];
	r = r*10 + ++(*p);
	r = r*10 + --(*p);

	exit(r % 256);
}
