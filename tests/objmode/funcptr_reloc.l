/* Exercises six_object()'s own new Obj6Data relocation branch
 * (native.c's queuefuncreloc()/six_object()) - a real FUNCTION's
 * address held in a global initializer element (`luaL_Reg`-shaped,
 * lauxlib.c's own real trigger, unmodified Lua 5.4) compiled straight
 * to a relocatable object file, not a standalone executable: unlike
 * tests/native/funcptr_global.l (the same shape, run for real as an
 * executable, six_finish()'s OWN direct-resolve branch), this file's
 * code hasn't been placed anywhere final yet at compile time - a real
 * link-time fixup (RelAbs64, six.h) is the only correct answer here,
 * even though `f` is defined in this SAME file. Only checked for
 * successful compilation + the object file's own magic bytes
 * (run-object-tests.sh's own established, intentionally shallow
 * level - no link.c yet to actually resolve and run it). */
typedef struct { char *name; int (*fn)(int); } Reg;

int f(int x)
{
	return x + 1;
}

static const Reg regs[] = {
	{"f", f},
	{0, 0}
};

int use(void)
{
	return regs[0].fn(1);
}
