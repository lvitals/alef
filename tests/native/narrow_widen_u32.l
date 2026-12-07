/* `(u64)(u32)x`: the 8->4 narrowing emits no instruction, so the
 * unsigned 4->8 widening must zero-extend explicitly (mov r32,r32) in
 * gen_expr(), gen_into() (promoted-local init) and argtoreg() (call
 * argument). u32 -> float must convert as unsigned: CVTSI2SD's 32-bit
 * form is signed. SQLite's portable sqlite3Multiply128() hit the first
 * shape (every float printed with ~1e-10 error). Expected exit: 31. */
extern void exit(int);

lint
id(lint v)
{
	return v;
}

void
main(void)
{
	lint a, a0, r;
	uint u;
	float d;

	a = (lint)0xcccccccc << 32 | (lint)0xcccccccd;
	a0 = (uint)a;
	r = 0;
	if(a0 == 0xcccccccd)
		r = r | 1;
	if(((lint)(uint)a >> 32) == 0)
		r = r | 2;
	if(id((uint)a) == 0xcccccccd)
		r = r | 4;
	u = 3000000000;
	d = u;
	if(d > 0.0)
		r = r | 8;
	d = (uint)a;
	if(d > 3400000000.0)
		r = r | 16;
	exit(r);
}
