/*
 * SysV amd64: RBX is callee-saved. The amd64 native backend uses RBX
 * as scratch for pointer/address work (struct field stores); the
 * prologue must spill/restore it so a foreign caller that keeps a
 * live value in RBX (Lua's luaD_precall) is not corrupted on return.
 * This exercises the RBX-using path; the spill itself is checked by
 * disassembly / by building vix against Lua.
 */
struct S {
	int a;
	int b;
};

static int bump(struct S *p)
{
	p->b = p->a + 1;
	return p->b;
}

int main(void)
{
	struct S s;

	s.a = 41;
	s.b = 0;
	if (bump(&s) != 42)
		return 1;
	if (s.b != 42)
		return 2;
	return 0;
}
