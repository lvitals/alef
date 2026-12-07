/* real C's `typedef struct S S;` forward-declared-then-completed idiom
 * (lua.h's own `lua_Debug`/`lua_State`): a function-pointer typedef with
 * a NAMED embedded parameter (`lua_CFunction`-shaped) opens a csymtab
 * scope for that parameter (c_param_bind()) that only a real function
 * prototype's own funproto()->c_param_proto_done() call ever closes -
 * a typedef never reaches either, so the scope leaked forward, stuck
 * open. The next unrelated prototype's own c_param_proto_done() call
 * then closed THAT leaked scope instead of its own (nonexistent) one,
 * evicting whatever tag got registered in between (here, S itself) at
 * that scope depth - so S's own later `struct S {...}` completion
 * patched a DIFFERENT, freshly re-entered Sym than the one the earlier
 * typedef still points through, leaving every USE of S permanently
 * "incomplete" even after its real body appears. Fixed in newtype()
 * (decl.c): close any parameter scope a declarator's own embedded
 * function-pointer type opened, the same way a real function
 * declaration always does. */
typedef void (*Callback)(int arg);

typedef struct S S;

extern int unrelated(void);

struct S {
	int a;
	int b;
};

int f(S *s)
{
	s->a = 1;
	s->b = 2;
	return s->a + s->b;
}

int main(void)
{
	S s;

	if(f(&s) != 3)
		return 1;
	return 0;
}
