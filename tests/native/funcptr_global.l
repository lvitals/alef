/* A real FUNCTION's own address as a global initializer ELEMENT -
 * lauxlib.c's own real trigger, unmodified Lua 5.4:
 *   static const luaL_Reg boxmt[] = {  // box metamethods
 *     {"__gc", boxgc},
 *     {"__close", boxgc},
 *     {NULL, NULL}
 *   };
 * (`luaL_Reg { const char *name; lua_CFunction func; }`, a table of
 * name/C-function pairs - the everyday shape every Lua library module
 * uses to register its own functions).
 *
 * Unlike a plain global's own address (`globaladdr()`) or a string
 * literal's (`stringaddr()`), a FUNCTION's real address is a CODE
 * address - only known after `six_encode()`'s own two-pass label
 * resolution runs, never available yet at `six_global()`/`writeinit()`
 * time (well before any encoding starts). `writeinit()`'s own new
 * OADDR-of-TFUNC branch queues a placeholder (`queuefuncreloc()`,
 * native.c) instead of computing an immediate value; `six_finish()`
 * (this test's own path - a standalone executable) resolves each one
 * directly once `six_encode()` returns its own `labeloff[]` - the
 * exact same `Elf64Base + elf64hdrsize(...) + labeloff[...]` sum
 * ALEAPC's own runtime computation of `&somefunc` already uses
 * (gen_expr()'s OADDR case), just baked into `data[]` ahead of time.
 * (`six_object()`'s own equivalent branch, exercised by
 * `tests/objmode/`, instead emits a real `Obj6Reloc` - obj6.h's own
 * format already had a `section` field anticipating exactly this.)
 *
 * Expected: regs[0].fn (double_) and regs[1].fn (triple) called
 * through their own real, stored function-pointer values - 5*2 +
 * 5*3 = 25. */
extern void exit(int);

typedef struct { char *name; int (*fn)(int); } Reg;

int double_(int x)
{
	return x * 2;
}

int triple(int x)
{
	return x * 3;
}

static const Reg regs[] = {
	{"double", double_},
	{"triple", triple},
	{0, 0}
};

void main(void)
{
	int r;

	r = regs[0].fn(5) + regs[1].fn(5);
	exit(r);
}
