/*
 * Microbenchmark: lua_getfield-shaped call — local + const + string.
 * Ideal: mov -N(%rbp),%rdi; mov $-1,%esi; mov $str,%rdx; call
 * without push %rax / pop %r* shuffle.
 *
 *   build/alefc -6 -o /tmp/call_leaf_field tests/codegen/call_leaf_field.c
 *   objdump -d --no-show-raw-insn /tmp/call_leaf_field | sed -n '/<test>:/,/^$/p'
 */
typedef struct lua_State lua_State;

extern int lua_getfield(lua_State *, int, const char *);

int
test(lua_State *L)
{
	return lua_getfield(L, -1, "k");
}

int
main(void)
{
	return test(0);
}
