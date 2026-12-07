/* 6l's THIRD real cross-file job: a real FUNCTION's address stored in
 * a GLOBAL data-segment slot (RelAbs64 - native.c's own
 * queuefuncreloc()/Obj6Reloc.section note), where the function itself
 * is defined in a DIFFERENT object file than the table holding its
 * address - real Lua 5.4's own actual shape everywhere (`static const
 * luaL_Reg funcs[] = {{"name", somefunc}, ...}`), just split across
 * two files here instead of one. */
int triple(int x)
{
	return x * 3;
}
